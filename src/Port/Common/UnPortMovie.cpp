// a movie played into a texture, decoded by the port's xmv player.
#include "EngineClasses.h"
#include "UnMovie.h"
#include "XmvMovie.h"
#include <algorithm>
#include <string>
#include <vector>

void PortMovieAudioQueue(const float* Stereo, int Frames);
int PortMovieAudioQueued();
void PortMovieAudioClear();

namespace {

class FPortMovie : public FMovie
{
public:
    FPortMovie(const FString& Filename, bool bInUseSound) : bUseSound(bInUseSound)
    {
        // loose, or a stretch of the disc image
        FString HostPath;
        SQWORD Offset = 0;
        INT Size = 0;
        bOpen = appPortLocateFile(*Filename, HostPath, Offset, Size) && Decoder.Open(*HostPath, Offset, Size);
        if (!bOpen)
            GLog->Logf(NAME_Warning, TEXT("Couldn't open movie file: %s"), *Filename);
    }

    UBOOL Play(UBOOL LoopMovie) override
    {
        if (!bOpen)
            return 0;
        bLoop = LoopMovie != 0;
        bPlaying = 1;
        bPaused = 0;
        bStopAtEnd = 0;
        StartTime = appSeconds();
        FramesShown = 0;
        Decoder.Rewind();
        PortMovieAudioClear();
        return 1;
    }
    void Pause(UBOOL bPause) override
    {
        if (bPause && !bPaused)
            PauseTime = appSeconds();
        else if (!bPause && bPaused)
            StartTime += appSeconds() - PauseTime;
        bPaused = bPause;
    }
    UBOOL IsPaused() override { return bPaused; }
    void StopNow() override
    {
        bPlaying = 0;
        if (bUseSound)
            PortMovieAudioClear();
    }
    void StopAtEnd() override { bStopAtEnd = 1; }
    UBOOL IsPlaying() override { return bPlaying; }
    INT GetWidth() override { return Decoder.GetWidth(); }
    INT GetHeight() override { return Decoder.GetHeight(); }
    void PreRender(void* RenderTarget, INT PosX, INT PosY) override {}

    // decodes up to the frame due now. a slow machine falls behind the clock instead of stalling on a long catch up.
    void Advance()
    {
        if (!bPlaying || bPaused)
            return;
        if (bUseSound && Decoder.HasAudio())
            FeedAudio();
        const DOUBLE Now = appSeconds();
        for (INT Decoded = 0;; Decoded++)
        {
            DOUBLE Due = Decoder.GetNextFrameTime();
            if (Due < 0.0)
            {
                if (!bLoop || bStopAtEnd)
                {
                    bPlaying = 0;
                    return;
                }
                Decoder.Rewind();
                StartTime = Now;
                Due = Decoder.GetNextFrameTime();
                if (Due < 0.0)
                {
                    bPlaying = 0;
                    return;
                }
            }
            if (Due > Now - StartTime)
                return;
            if (Decoded == MaxFramesPerUpdate)
            {
                StartTime = Now - Due;
                return;
            }
            Decoder.NextFrame();
        }
    }

    void RenderToRGBAArray(BYTE* Pixels) override
    {
        Advance();
        const INT Width = Decoder.GetWidth(), Height = Decoder.GetHeight();
        const BYTE* YPlane = Decoder.GetPlane(0);
        const BYTE* UPlane = Decoder.GetPlane(1);
        const BYTE* VPlane = Decoder.GetPlane(2);
        const INT YStride = Decoder.GetStride(0), CStride = Decoder.GetStride(1);
        for (INT Y = 0; Y < Height; Y++)
        {
            for (INT X = 0; X < Width; X++, Pixels += 4)
            {
                const INT L = 298 * (YPlane[Y * YStride + X] - 16);
                const INT U = UPlane[(Y >> 1) * CStride + (X >> 1)] - 128;
                const INT V = VPlane[(Y >> 1) * CStride + (X >> 1)] - 128;
                Pixels[0] = static_cast<BYTE>(std::clamp((L + 516 * U + 128) >> 8, 0, 255));
                Pixels[1] = static_cast<BYTE>(std::clamp((L - 100 * U - 208 * V + 128) >> 8, 0, 255));
                Pixels[2] = static_cast<BYTE>(std::clamp((L + 409 * V + 128) >> 8, 0, 255));
                Pixels[3] = 255;
            }
        }
    }

private:
    // keeps about a second queued, enough to ride over a packet boundary
    void FeedAudio()
    {
        std::vector<float> Samples;
        while (PortMovieAudioQueued() + static_cast<int>(Samples.size() / 2) < 44100 && Decoder.ReadAudio(Samples))
        {
        }
        if (!Samples.empty())
            PortMovieAudioQueue(Samples.data(), static_cast<int>(Samples.size() / 2));
    }

    static const INT MaxFramesPerUpdate = 4;
    bool bUseSound = false;
    FXmvMovie Decoder;
    bool bOpen = false;
    bool bLoop = false;
    UBOOL bPlaying = 0;
    UBOOL bPaused = 0;
    UBOOL bStopAtEnd = 0;
    DOUBLE StartTime = 0.0;
    DOUBLE PauseTime = 0.0;
    INT FramesShown = 0;
};

}

FMovie* NewPortMovie(const FString& Filename, UBOOL bUseSound) { return new FPortMovie(Filename, bUseSound != 0); }
