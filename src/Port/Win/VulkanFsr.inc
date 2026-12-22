// FSR 3.1 and FSR 4 for VulkanGfx.cpp, through AMD's FidelityFX API. included inside its anonymous namespace, after the temporal AA
// and before the upscaler that the frame loop picks (ActiveUpscaler).
//
// how it fits the frame: the world is drawn at the render size (the game's image, and every target of its size, are made smaller by
// GRenderScale, see EffectiveSsaa), jittered, with the motion vectors and a copy of the depth beside it. SceneDone hands those to
// Dispatch, which makes the picture at the game's size in GFsrOut. the hud is then drawn over the render sized image as always, and
// when the frame is shown FsrComposePS puts the upscaled world back wherever the hud did not draw (see PresentImage).
//
// the two versions are the same API: the version query lists what this card can run and the one picked here (by name: "FSR 3.1.x",
// "FSR 4.x.y") is passed as the version override when the context is made.

// the dispatch description wants resources as VkImages with a state it can restore them to
FfxApiResource FsrResource(FImage& Image, uint32_t State, bool Storage)
{
    VkImageCreateInfo Info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    Info.imageType = VK_IMAGE_TYPE_2D;
    Info.format = Image.Format;
    Info.extent = {static_cast<uint32_t>(Image.Width), static_cast<uint32_t>(Image.Height), 1};
    Info.mipLevels = 1;
    Info.arrayLayers = 1;
    Info.usage = Storage ? VK_IMAGE_USAGE_STORAGE_BIT : 0;
    return ffxApiGetResourceVK(reinterpret_cast<void*>(Image.Image), ffxApiGetImageResourceDescriptionVK(Image.Image, Info, 0), State);
}

void FsrMessage(uint32_t Type, const wchar_t* Text)
{
    LogError("FSR: %s: %ls\n", Type == FFX_API_MESSAGE_TYPE_ERROR ? "error" : "warning", Text ? Text : L"");
}

// the upscaler's picture, the size of the game's image
bool EnsureFsrOutput(int Width, int Height)
{
    if (GFsrOut.Image && GFsrOut.Width == Width && GFsrOut.Height == Height)
        return true;
    DestroyImage(GFsrOut);
    if (!CreateImage(GFsrOut, VK_FORMAT_R16G16B16A16_SFLOAT, Width, Height, 1, 1, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, false, VK_IMAGE_ASPECT_COLOR_BIT))
    {
        LogError("FSR: the %dx%d output image could not be made\n", Width, Height);
        return false;
    }
    return true;
}

class FFsrUpscaler : public IUpscaler
{
public:
    explicit FFsrUpscaler(int KindIn) : Kind(KindIn) {}

    const char* Name() const override { return Kind ? "FSR 4" : "FSR 3.1"; }

    bool Usable() override
    {
        if (GUpscaler < 2 || (GUpscaler - 2) / FsrPresets != Kind || GSplitScreen || !FsrAvailable(GUpscaler))
            return false;
        // the images follow the render scale a frame after it is chosen
        return GSsaaApplied == EffectiveSsaa() && !GPostShaderFailed[PsCopy] && !GPostShaderFailed[PsFsrCompose];
    }

    int JitterPhases(int RenderW, int OutputW) const override { return FsrJitterPhases(RenderW, OutputW); }

    void* Dispatch(const UpscalerFrame& F) override
    {
        FImage* Color = static_cast<FImage*>(F.Color);
        FImage* Depth = static_cast<FImage*>(F.Depth);
        FImage* Velocity = static_cast<FImage*>(F.Velocity);
        if (!Color || !Depth || !Velocity || !Color->Image || !Depth->Image || !Velocity->Image || F.RenderW <= 0 || F.OutputW <= 0)
            return nullptr;
        if (!EnsureContext(F) || !EnsureFsrOutput(F.OutputW, F.OutputH))
            return nullptr;
        // the layouts the declared states mean, which the dispatch also leaves them in
        EndRenderingNow();
        Transition(*Color, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        Transition(*Depth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        Transition(*Velocity, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        Transition(GFsrOut, VK_IMAGE_LAYOUT_GENERAL);

        ffxDispatchDescUpscale D = {};
        D.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
        D.commandList = Cmd();
        D.color = FsrResource(*Color, FFX_API_RESOURCE_STATE_COMPUTE_READ, false);
        D.depth = FsrResource(*Depth, FFX_API_RESOURCE_STATE_COMPUTE_READ, false);
        D.motionVectors = FsrResource(*Velocity, FFX_API_RESOURCE_STATE_COMPUTE_READ, false);
        D.output = FsrResource(GFsrOut, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS, true);
        D.jitterOffset.x = F.JitterX;
        D.jitterOffset.y = F.JitterY;
        // the vectors are fractions of the image (previous minus current), the upscaler wants pixels of the render size
        D.motionVectorScale.x = static_cast<float>(F.RenderW);
        D.motionVectorScale.y = static_cast<float>(F.RenderH);
        D.renderSize.width = static_cast<uint32_t>(F.RenderW);
        D.renderSize.height = static_cast<uint32_t>(F.RenderH);
        D.upscaleSize.width = static_cast<uint32_t>(F.OutputW);
        D.upscaleSize.height = static_cast<uint32_t>(F.OutputH);
        // the sharpness setting is RCAS's, in stops (0 the sharpest, 2 the softest): a gentler version of it here
        D.enableSharpening = GFsrSharpness < 2.f;
        D.sharpness = std::min(std::max((1.f - GFsrSharpness * 0.5f) * 0.5f, 0.f), 1.f);
        D.frameTimeDelta = F.FrameSeconds * 1000.f;
        D.preExposure = 1.f;
        D.reset = F.Reset;
        D.cameraNear = F.NearPlane;
        D.cameraFar = F.FarPlane;
        D.cameraFovAngleVertical = F.VerticalFov;
        // the engine's unit is about 1.9 cm
        D.viewSpaceToMetersFactor = 0.019f;
        D.flags = F.Hdr ? 0u : static_cast<uint32_t>(FFX_UPSCALE_FLAG_NON_LINEAR_COLOR_SRGB);

        const ffxReturnCode_t Code = GFfx.Dispatch(&Context, &D.header);
        // what it bound is not what the scene draws expect
        GDyn.Pipeline = VK_NULL_HANDLE;
        GDyn.Valid = false;
        // the post passes read the depth copy as a depth image
        Transition(*Depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
        if (Code != FFX_API_RETURN_OK)
        {
            static int Reports = 0;
            if (Reports++ < 5)
                LogError("FSR: the dispatch failed (code %u)\n", static_cast<unsigned>(Code));
            return nullptr;
        }
        return &GFsrOut;
    }

    void Release() override { DropContext(); }

private:
    // a context fits one pair of sizes and one set of flags
    bool EnsureContext(const UpscalerFrame& F)
    {
        const uint32_t Flags = FFX_UPSCALE_ENABLE_AUTO_EXPOSURE | (F.Hdr ? FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE : FFX_UPSCALE_ENABLE_NON_LINEAR_COLORSPACE)
            | (FsrDebug() ? static_cast<uint32_t>(FFX_UPSCALE_ENABLE_DEBUG_CHECKING) : 0u);
        if (Context && CtxRenderW == F.RenderW && CtxRenderH == F.RenderH && CtxOutW == F.OutputW && CtxOutH == F.OutputH && CtxFlags == Flags)
            return true;
        DropContext();
        if (!GFfx.Create || GFsrBroken[Kind])
            return false;
        ffxCreateContextDescUpscale Create = {};
        Create.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
        Create.flags = Flags;
        Create.maxRenderSize.width = static_cast<uint32_t>(F.RenderW);
        Create.maxRenderSize.height = static_cast<uint32_t>(F.RenderH);
        Create.maxUpscaleSize.width = static_cast<uint32_t>(F.OutputW);
        Create.maxUpscaleSize.height = static_cast<uint32_t>(F.OutputH);
        Create.fpMessage = FsrMessage;
        ffxCreateBackendVKDesc Backend = {};
        Backend.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK;
        Backend.deviceContext = FsrDeviceContext();
        ffxCreateContextDescUpscaleVersion Built = {};
        Built.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION;
        Built.version = FFX_UPSCALER_VERSION;
        ffxOverrideVersion Override = {};
        Override.header.type = FFX_API_DESC_TYPE_OVERRIDE_VERSION;
        Override.versionId = GFsrVersion[Kind].Id;
        Create.header.pNext = &Backend.header;
        Backend.header.pNext = &Built.header;
        Built.header.pNext = &Override.header;
        ffxContext Made = nullptr;
        const ffxReturnCode_t Code = GFfx.Create(&Made, &Create.header, nullptr);
        if (Code != FFX_API_RETURN_OK || !Made)
        {
            LogError("FSR: the %s context could not be made (code %u): it is not offered any more\n", Name(), static_cast<unsigned>(Code));
            GFsrBroken[Kind] = true;
            return false;
        }
        Context = Made;
        CtxRenderW = F.RenderW;
        CtxRenderH = F.RenderH;
        CtxOutW = F.OutputW;
        CtxOutH = F.OutputH;
        CtxFlags = Flags;
        LogError("FSR: %s %s, render %dx%d to %dx%d\n", Name(), GFsrVersion[Kind].Name.c_str(), F.RenderW, F.RenderH, F.OutputW, F.OutputH);
        return true;
    }

    // the gpu may still be using it: it goes when this frame's work is done
    void DropContext()
    {
        if (!Context)
            return;
        ffxContext Old = Context;
        PfnFfxDestroyContext Destroy = GFfx.Destroy;
        Context = nullptr;
        Defer([Old, Destroy]() mutable { Destroy(&Old, nullptr); });
    }

    int Kind;
    ffxContext Context = nullptr;
    int CtxRenderW = 0, CtxRenderH = 0, CtxOutW = 0, CtxOutH = 0;
    uint32_t CtxFlags = 0;
};

FFsrUpscaler GFsr3Upscaler(0);
FFsrUpscaler GFsr4Upscaler(1);

// the context goes with the images it was made for
void FsrReleaseContexts()
{
    GFsr3Upscaler.Release();
    GFsr4Upscaler.Release();
}
