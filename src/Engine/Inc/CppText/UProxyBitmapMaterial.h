    FBaseTexture* GetRenderInterface() override { return TextureInterface; }
    // the render texture this material stands for
    FBaseTexture* TextureInterface; // 0x80

    // 0x0005c3ce. takes the texture's format, clamping and size.
    void SetTextureInterface(FBaseTexture* InTexture)
    {
        TextureInterface = InTexture;
        if (!InTexture)
            return;
        Format = InTexture->GetFormat();
        UClampMode = TextureInterface->GetUClamp();
        VClampMode = TextureInterface->GetVClamp();
        UClamp = USize = TextureInterface->GetWidth();
        VClamp = VSize = TextureInterface->GetHeight();
        UBits = appCeilLogTwo(UClamp);
        VBits = appCeilLogTwo(VClamp);
    }
