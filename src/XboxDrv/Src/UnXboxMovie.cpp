// the xbox XMV movie player, 0x00238d2b to 0x00239c2f. decoder, d3d and file calls are fatal stand-ins.
#include "XboxDrv.h"
#include <string.h>

namespace
{
    // the kernel, d3d and file stand-ins carry the movie player's own start address
    const DWORD XMV_CALLS = 0x00238d2b;
    enum { XMV_NEWFRAME = 1, XMV_ENDOFFILE = 2, XMV_FAIL = 3 };
    const INT XE_FAIL = static_cast<INT>(0x80004005);
    const INT XE_BADPARAM = static_cast<INT>(0x80004005);
    const DWORD XErrorIoIncomplete = 0x3e4;
    const DWORD XErrorIoPending = 0x3e5;
    typedef void* XFileHandle;
    const XFileHandle XInvalidFile = reinterpret_cast<XFileHandle>(-1);

    // 0x20 bytes on the xbox: event, internal and offset words
    struct FXOverlapped { DWORD Words[5]; };

    INT XMVDecoder_CreateFromFile(DWORD, const TCHAR*, void**) { NOT_DECOMPILED(0x002d2b0d); return -1; }
    INT XMVDecoder_CreateFromPackets(DWORD, void*, void*, void*, void*, void**) { NOT_DECOMPILED(0x002d2d3a); return -1; }
    void XMVDecoder_Close(void*) { NOT_DECOMPILED(0x002d3051); }
    void XMVDecoder_GetVideoDescriptor(void*, void*) { NOT_DECOMPILED(0x002d3135); }
    void XMVDecoder_GetAudioDescriptor(void*, DWORD, void*) { NOT_DECOMPILED(0x002d3151); }
    INT XMVDecoder_EnableAudioStream(void*, DWORD, DWORD, DWORD, DWORD) { NOT_DECOMPILED(0x002d31e9); return -1; }
    void XMVDecoder_Rewind(void*) { NOT_DECOMPILED(0x002d3368); }
    void XMVDecoder_StopPlaying(void*) { NOT_DECOMPILED(0x002d33ee); }
    void XMVDecoder_TerminateImmediately(void*) { NOT_DECOMPILED(0x002d33f9); }
    void XMVDecoder_GetNextFrame(void*, void*, INT*, DWORD) { NOT_DECOMPILED(0x002d35c4); }
    void* D3D_CreateTexture(DWORD, DWORD, DWORD) { NOT_DECOMPILED(0x003a5570); return nullptr; }
    void D3D_ClearTexture(void*) { NOT_DECOMPILED(XMV_CALLS); }
    void* D3D_GetSurface(void*) { NOT_DECOMPILED(XMV_CALLS); return nullptr; }
    void D3D_Release(void*) { NOT_DECOMPILED(XMV_CALLS); }
    void D3D_EnableOverlay(UBOOL) { NOT_DECOMPILED(XMV_CALLS); }
    UBOOL D3D_GetOverlayUpdateStatus() { NOT_DECOMPILED(XMV_CALLS); return 0; }
    void D3D_UpdateOverlay(void*, const INT*, const INT*, UBOOL, DWORD) { NOT_DECOMPILED(XMV_CALLS); }
    void D3D_ClearScreen() { NOT_DECOMPILED(XMV_CALLS); }
    // the xbox writes the state and four textured vertices inline
    void D3D_DrawVideoQuad(void*, UBOOL, FLOAT, FLOAT, FLOAT, FLOAT, FLOAT, FLOAT) { NOT_DECOMPILED(XMV_CALLS); }
    void* XPhysicalAlloc(DWORD) { NOT_DECOMPILED(XMV_CALLS); return nullptr; }
    void XPhysicalFree(void*) { NOT_DECOMPILED(XMV_CALLS); }
    XFileHandle XCreateFileForMovie(const TCHAR*) { NOT_DECOMPILED(0x00017462); return XInvalidFile; }
    void XCloseFile(XFileHandle) { NOT_DECOMPILED(XMV_CALLS); }
    UBOOL XReadFile(XFileHandle, void*, DWORD, FXOverlapped*) { NOT_DECOMPILED(XMV_CALLS); return 0; }
    UBOOL XGetOverlappedResult(XFileHandle, FXOverlapped*, DWORD*, UBOOL) { NOT_DECOMPILED(XMV_CALLS); return 0; }
    DWORD XGetLastError() { NOT_DECOMPILED(XMV_CALLS); return 0; }

    INT HResultFromError(DWORD Error)
    {
        return static_cast<INT>(Error) < 1 ? static_cast<INT>(Error) : static_cast<INT>((Error & 0xffff) | 0x80070000);
    }

    // packets read from a file or memory, the decoder's callbacks. 0x38 bytes.
    struct FXMVPacketSource
    {
        DWORD BufferSize = 0;           // 0x00
        BYTE* Current = nullptr;        // 0x04
        BYTE* Ready = nullptr;          // 0x08
        BYTE* Loading = nullptr;        // 0x0c
        XFileHandle File = nullptr;     // 0x10
        FXOverlapped Overlapped = {};   // 0x14
        DWORD Offset = 0;               // 0x1c, inside the overlapped on the xbox
        DWORD OffsetHigh = 0;           // 0x20
        BYTE* Memory = nullptr;         // 0x28
        DWORD MemorySize = 0;           // 0x2c
        DWORD MemoryPos = 0;            // 0x30
        DWORD PendingSize = 0;          // 0x34
    };

    // 0x0023984b
    INT GetNextFilePacket(FXMVPacketSource* Source, BYTE** Packet, DWORD* Size)
    {
        if (!Source)
            return XE_FAIL;
        DWORD Transferred = 0;
        if (!XGetOverlappedResult(Source->File, &Source->Overlapped, &Transferred, 0))
        {
            const DWORD Error = XGetLastError();
            if (Error != XErrorIoIncomplete)
                return HResultFromError(Error);
            *Packet = nullptr;
            *Size = 0;
            return 0;
        }
        Source->Current = Source->Ready;
        Source->Ready = Source->Loading;
        Source->Loading = nullptr;
        *Size = Transferred;
        *Packet = Source->Ready;
        return 0;
    }

    // 0x002398c4
    INT ReadNextFilePacket(FXMVPacketSource* Source, DWORD Offset, DWORD OffsetHigh, DWORD Size)
    {
        if (!Source)
            return XE_FAIL;
        if (!Size)
            return 0;
        Source->Offset = Offset;
        Source->OffsetHigh = OffsetHigh;
        if (Source->BufferSize < Size)
            return XE_FAIL;
        Source->Loading = Source->Current;
        Source->Current = nullptr;
        if (!XReadFile(Source->File, Source->Loading, Size, &Source->Overlapped) && XGetLastError() != XErrorIoPending)
            return HResultFromError(XGetLastError());
        return 0;
    }

    // 0x00239946
    INT GetNextMemoryPacket(FXMVPacketSource* Source, BYTE** Packet, DWORD* Size)
    {
        if (!Source)
            return XE_FAIL;
        DWORD Count = Source->MemorySize - Source->MemoryPos;
        if (Source->PendingSize < Count)
            Count = Source->PendingSize;
        memcpy(Source->Loading, Source->Memory + Source->MemoryPos, Count);
        BYTE* Previous = Source->Ready;
        Source->MemoryPos += Count;
        Source->Ready = Source->Loading;
        Source->Loading = Previous;
        *Size = Count;
        *Packet = Source->Ready;
        return 0;
    }

    // 0x002399a6
    INT ReadNextMemoryPacket(FXMVPacketSource* Source, DWORD, DWORD, DWORD Size)
    {
        if (!Source || Source->BufferSize < Size)
            return XE_FAIL;
        Source->PendingSize = Size;
        return 0;
    }

    // 0x00239494, vtable 0x003fbbdc. 0x98 bytes.
    class FXMVPlayer
    {
    public:
        // 0x002399e7 and 0x00239aa8
        virtual ~FXMVPlayer() { Close(); }

        void* Decoder = nullptr;        // 0x04
        DWORD Width = 0;                // 0x08
        DWORD Height = 0;               // 0x0c
        DWORD FramesPerSecond = 0;      // 0x10
        DWORD NumAudioStreams = 0;      // 0x14
        DWORD AudioDesc[5] = { 0 };     // 0x18
        void* Textures[2] = { nullptr, nullptr }; // 0x2c
        DWORD TextureIndex = 0;         // 0x34
        void* Shown = nullptr;          // 0x38
        void* Decoding = nullptr;       // 0x3c
        void* Pending = nullptr;        // 0x40
        INT   FrameCount = -1;          // 0x44
        INT   bPlaying = 0;             // 0x48
        INT   bOverlay = 0;             // 0x4c
        INT   bLoop = 0;                // 0x54
        void* Device = nullptr;         // 0x58
        FXMVPacketSource Source;        // 0x5c
        void* PhysicalBuffer = nullptr; // 0x94

        // 0x002394d8
        void Close()
        {
            if (bOverlay)
            {
                D3D_EnableOverlay(0);
                bOverlay = 0;
            }
            if (Decoder)
            {
                XMVDecoder_Close(Decoder);
                Decoder = nullptr;
            }
            Width = Height = FramesPerSecond = NumAudioStreams = 0;
            memset(AudioDesc, 0, sizeof(AudioDesc));
            for (INT i = 0; i < 2; i++)
            {
                if (Textures[i])
                    D3D_Release(Textures[i]);
                Textures[i] = nullptr;
            }
            FrameCount = -1;
            bPlaying = 0;
            if (Source.File != XInvalidFile && Source.File)
            {
                XCloseFile(Source.File);
                Source.File = XInvalidFile;
            }
            if (Source.Memory)
            {
                appFree(Source.Memory);
                Source.Memory = nullptr;
            }
            if (PhysicalBuffer)
            {
                XPhysicalFree(PhysicalBuffer);
                PhysicalBuffer = nullptr;
            }
        }

        // 0x00239574
        INT Finish(DWORD Format, void* InDevice, UBOOL bCreateTextures, UBOOL bEnableAudio)
        {
            XMVDecoder_GetVideoDescriptor(Decoder, &Width);
            if (bEnableAudio)
            {
                for (DWORD Stream = 0; Stream < NumAudioStreams; Stream++)
                {
                    XMVDecoder_GetAudioDescriptor(Decoder, Stream, AudioDesc);
                    const INT Status = XMVDecoder_EnableAudioStream(Decoder, Stream, 0, 0, 0);
                    if (Status < 0)
                    {
                        GLog->Logf(NAME_Warning, TEXT("Unable to enable audio stream 0 (error %x)\n"), Status);
                        Close();
                        GError->Logf(TEXT("discread: Unable to enable XMV audio stream"));
                        return Status;
                    }
                }
            }
            for (INT i = 0; i < 2; i++)
            {
                Textures[i] = nullptr;
                if (bCreateTextures)
                {
                    Textures[i] = D3D_CreateTexture(Width, Height, Format);
                    if (!Textures[i])
                    {
                        const INT Status = static_cast<INT>(0x8007000e);
                        GLog->Logf(NAME_Warning, TEXT("Unable to create texture %d (error %x)\n"), i, Status);
                        Close();
                        GError->Logf(TEXT("discread: Unable to create XMV texture %d"), i);
                        return Status;
                    }
                    D3D_ClearTexture(Textures[i]);
                }
            }
            Shown = Textures[0];
            TextureIndex = 0;
            Decoding = Textures[1];
            Pending = nullptr;
            bPlaying = 1;
            return 0;
        }

        // 0x002399fd
        INT OpenFile(const FString& Filename, DWORD Format, void* InDevice, UBOOL bCreateTextures, UBOOL bEnableAudio, INT bInLoop)
        {
            bLoop = bInLoop;
            if (!bCreateTextures)
            {
                GLog->Logf(NAME_Warning, TEXT("Bad parameter to OpenFile()\n"));
                return static_cast<INT>(0x80004005);
            }
            const INT Status = XMVDecoder_CreateFromFile(4, *Filename, &Decoder);
            if (Status < 0)
            {
                GLog->Logf(NAME_Warning, TEXT("Unable to create XMV Decoder for %s (error: %x)\n"), *Filename, Status);
                GError->Logf(TEXT("discread: Failed to create XMV decoder for file: %s"), *Filename);
                return Status;
            }
            return Finish(Format, InDevice, bCreateTextures, bEnableAudio);
        }

        // 0x00239ac9
        INT OpenStreaming(const FString& Filename, DWORD Format, void* InDevice, UBOOL bCreateTextures, UBOOL bEnableAudio, INT bInLoop)
        {
            struct { DWORD Unknown0, FirstPacket, MaxPacket; BYTE Rest[0x1000 - 12]; } Header;
            bLoop = bInLoop;
            Source = FXMVPacketSource();
            Source.File = XCreateFileForMovie(*Filename);
            if (Source.File == XInvalidFile)
            {
                Close();
                return static_cast<INT>(0x80070057);
            }
            Source.Offset = Source.OffsetHigh = 0;
            if (!XReadFile(Source.File, &Header, 0x1000, &Source.Overlapped) && XGetLastError() != XErrorIoPending)
            {
                Close();
                return XE_FAIL;
            }
            DWORD Transferred = 0;
            if (XGetOverlappedResult(Source.File, &Source.Overlapped, &Transferred, 1) && Transferred == 0x1000
                && XMVDecoder_CreateFromPackets(4, &Header, &Source, reinterpret_cast<void*>(GetNextFilePacket), reinterpret_cast<void*>(ReadNextFilePacket), &Decoder) >= 0
                && Header.FirstPacket <= Header.MaxPacket)
            {
                BYTE* Buffer = static_cast<BYTE*>(XPhysicalAlloc(Header.MaxPacket * 2));
                Source.Ready = Buffer + Header.MaxPacket;
                PhysicalBuffer = Buffer;
                Source.BufferSize = Header.MaxPacket;
                Source.Loading = Buffer;
                Source.Offset = Source.OffsetHigh = 0;
                if (XReadFile(Source.File, Buffer, Header.FirstPacket, &Source.Overlapped) || XGetLastError() == XErrorIoPending)
                    return Finish(Format, InDevice, bCreateTextures, bEnableAudio);
            }
            Close();
            return XE_FAIL;
        }

        // 0x00239c2f
        INT OpenFromMemory(BYTE* Data, DWORD Size, DWORD Format, void* InDevice, UBOOL bCreateTextures, UBOOL bEnableAudio, INT bInLoop)
        {
            struct { DWORD Unknown0, FirstPacket, MaxPacket; } Header;
            Source.Memory = nullptr;
            Source.MemoryPos = 0;
            bLoop = bInLoop;
            if (Size < 0x1000)
            {
                Close();
                return XE_FAIL;
            }
            memcpy(&Header, Data, sizeof(Header));
            if (XMVDecoder_CreateFromPackets(4, nullptr, &Source, reinterpret_cast<void*>(GetNextMemoryPacket), reinterpret_cast<void*>(ReadNextMemoryPacket), &Decoder) < 0
                || Header.MaxPacket < Header.FirstPacket)
            {
                Close();
                return XE_FAIL;
            }
            BYTE* Buffer = static_cast<BYTE*>(XPhysicalAlloc(Header.MaxPacket * 2));
            Source.MemoryPos = 0;
            PhysicalBuffer = Buffer;
            Source.Loading = Buffer;
            Source.Ready = Buffer + Header.MaxPacket;
            Source.BufferSize = Header.MaxPacket;
            Source.PendingSize = Header.FirstPacket;
            return Finish(Format, InDevice, bCreateTextures, bEnableAudio);
        }

        // 0x002396c9
        void* AdvanceTexture()
        {
            void* Surface = D3D_GetSurface(Decoding);
            INT Result = 0;
            XMVDecoder_GetNextFrame(Decoder, Surface, &Result, 0);
            if (Result == XMV_NEWFRAME)
            {
                FrameCount++;
                Shown = Decoding;
                TextureIndex = (TextureIndex - 1) & 1;
                Decoding = Textures[TextureIndex];
            }
            else
                HandleFrameEnd(Result);
            if (Surface)
                D3D_Release(Surface);
            return FrameCount < 0 ? nullptr : Shown;
        }

        // 0x00239760
        void* AdvanceOverlay()
        {
            if (Pending && D3D_GetOverlayUpdateStatus())
            {
                Decoding = Shown;
                Shown = Pending;
                Pending = nullptr;
            }
            void* Surface = Decoding ? D3D_GetSurface(Decoding) : nullptr;
            INT Result = 0;
            XMVDecoder_GetNextFrame(Decoder, Surface, &Result, 0);
            if (Result == XMV_NEWFRAME)
            {
                FrameCount++;
                Pending = Decoding;
                Decoding = nullptr;
            }
            else
                HandleFrameEnd(Result);
            if (Surface)
                D3D_Release(Surface);
            return Result == XMV_NEWFRAME ? Pending : nullptr;
        }

        void HandleFrameEnd(INT Result)
        {
            if (Result == XMV_ENDOFFILE)
            {
                if (bLoop == 1)
                    XMVDecoder_Rewind(Decoder);
                else
                    bPlaying = 0;
            }
            else if (Result == XMV_FAIL)
            {
                bPlaying = 0;
                GError->Logf(TEXT("discread: XMV_FAIL while decoding"));
            }
        }
    };

    // vtable 0x003fb324
    class FXboxMovie : public BaseMovie
    {
    public:
        // 0x00238d78
        ~FXboxMovie() override { Player.Close(); }

        // 0x00239138
        UBOOL GetVideoSize(FString Filename, DWORD* OutWidth, DWORD* OutHeight)
        {
            FXMVPlayer Probe;
            const INT Status = Probe.OpenFile(Filename, 0x12, DeviceHandle, 0, 0, 0);
            if (Status >= 0)
            {
                *OutWidth = Probe.Width;
                *OutHeight = Probe.Height;
            }
            Probe.Close();
            return Status >= 0;
        }

        // 0x00238d2b
        void Attach(void* Device, void* bTexture) override
        {
            SourceType = 0;
            bHasColor = 0;
            Unknown0D0 = 0;
            Callback = nullptr;
            bYuv = 1;
            UnknownB4 = 1;
            bFullscreen = 1;
            bUseTexture = bTexture != nullptr;
            DeviceHandle = Device;
        }

        // 0x002392f3
        UBOOL Open(FString Filename, INT Fill, INT Unknown0, INT Unknown1, BYTE bFullscreenMovie, INT X, INT Y, INT W, INT H, INT Unknown3) override
        {
            if (Filename == TEXT("") || GFileManager->FileSize(*Filename) < 1)
            {
                GLog->Logf(NAME_Warning, TEXT("Couldn't open movie file: %s"), *Filename);
                return 0;
            }
            bFullscreen = bFullscreenMovie;
            Callback = reinterpret_cast<void (*)()>(static_cast<PTRINT>(Unknown3));
            if (!bFullscreenMovie)
            {
                GLog->Logf(TEXT("StartMovie"));
                bHasColor = 0;
                bYuv = 0;
                bUseTexture = 1;
            }
            else
            {
                Color = static_cast<DWORD>(Fill);
                bHasColor = (Color >> 24) != 0;
                GLog->Logf(TEXT("StartMovie with m_PlaybackRect (%d, %d), (%d, %d)"), X, Y, W, H);
                Rect[0] = X;
                Rect[1] = Y;
                Rect[2] = W;
                Rect[3] = H;
                if (DeviceHandle)
                    D3D_ClearScreen();
            }
            if (Create(Filename, Unknown0, Unknown1) >= 0)
                return 1;
            GLog->Logf(NAME_Warning, TEXT("Unable to create XMV Decoder"));
            return 0;
        }

        // 0x00238db5
        void Stop(BYTE bTerminate, BYTE bCloseFile) override
        {
            if (!Player.bPlaying)
                return;
            if (bTerminate)
                XMVDecoder_TerminateImmediately(Player.Decoder);
            else
                XMVDecoder_StopPlaying(Player.Decoder);
            Player.bLoop = 0;
            if (bCloseFile)
                Player.Close();
            if (Callback)
                Callback();
        }

        INT GetState() override { return Player.bPlaying; }

        // 0x00238e12
        UBOOL Update(void* Device, INT* OutTexture) override
        {
            if (OutTexture)
                *OutTexture = 0;
            if (!Player.bPlaying)
                return 0;
            const FLOAT SizeX = static_cast<FLOAT>(Player.Width);
            const FLOAT SizeY = static_cast<FLOAT>(Player.Height);
            void* Texture = bUseTexture ? Player.AdvanceTexture() : Player.AdvanceOverlay();
            if (!Player.bPlaying)
            {
                Player.Close();
                if (Callback)
                    Callback();
                return 0;
            }
            if (Texture)
            {
                if (!bFullscreen)
                {
                    if (OutTexture)
                        *OutTexture = static_cast<INT>(reinterpret_cast<PTRINT>(Texture));
                }
                else if (!bUseTexture)
                {
                    const INT Source[4] = { 0, 0, static_cast<INT>(Player.Width), static_cast<INT>(Player.Height) };
                    void* Surface = D3D_GetSurface(Texture);
                    D3D_UpdateOverlay(Surface, Source, Rect, bHasColor != 0, bHasColor ? Color : 0);
                    D3D_Release(Surface);
                }
                else
                {
                    const FLOAT Top = static_cast<FLOAT>(Rect[1]);
                    const FLOAT Height = static_cast<FLOAT>(Rect[3] - Rect[1]);
                    const FLOAT Left = static_cast<FLOAT>(Rect[0]);
                    D3D_DrawVideoQuad(Texture, bYuv != 0, Left, Top + Height, Height * SizeX / SizeY + Left, Top, SizeX, SizeY);
                }
            }
            return 1;
        }

        // 0x002390f8
        void Serialize(FArchive& Ar) override
        {
            Ar.CountBytes(&Player, 0xd8);
            const FMemCount Count = { 1, Unknown0D0, Unknown0D0 };
            Ar.CountBytes('M', Count);
        }

    private:
        // 0x00239271
        INT Create(FString Filename, UBOOL bEnableAudio, INT bLoop)
        {
            DWORD Format = 0x24;
            if (!bUseTexture)
            {
                Player.Device = DeviceHandle;
                D3D_EnableOverlay(1);
                Player.bOverlay = 1;
            }
            else if (!bYuv)
                Format = 0x12;
            return Dispatch(Filename, Format, bEnableAudio, bLoop);
        }

        // 0x002391ba
        INT Dispatch(FString Filename, DWORD Format, UBOOL bEnableAudio, INT bLoop)
        {
            if (SourceType == 0)
                return Player.OpenFile(Filename, Format, DeviceHandle, 1, bEnableAudio, bLoop);
            if (SourceType == 1)
                return Player.OpenStreaming(Filename, Format, DeviceHandle, 1, bEnableAudio, bLoop);
            if (SourceType == 2)
                return Player.OpenFromMemory(nullptr, 0, Format, DeviceHandle, 1, bEnableAudio, bLoop);
            return XE_FAIL;
        }

        FXMVPlayer Player;              // 0x08
        INT   SourceType = 0;           // 0xa0
        INT   bFullscreen = 1;          // 0xa4
        INT   bYuv = 1;                 // 0xa8
        INT   bUseTexture = 0;          // 0xac
        INT   bHasColor = 0;            // 0xb0
        INT   UnknownB4 = 1;            // 0xb4
        void* DeviceHandle = nullptr;   // 0xb8
        DWORD Color = 0;                // 0xbc
        INT   Rect[4] = { 0, 0, 0, 0 }; // 0xc0
        DWORD Unknown0D0 = 0;           // 0xd0
        void (*Callback)() = nullptr;   // 0xd4
    };
}

// builds the player; UXboxClient::CreateMoviePlayer stands in front of this.
BaseMovie* NewXboxMoviePlayer()
{
    return new FXboxMovie;
}
