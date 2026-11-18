// the vita's sound output: a bgm port, which takes the mixer's 44.1 khz, fed by its own thread
#include "PortAudio.h"
#include "VitaLog.h"
#include <atomic>
#include <psp2/audioout.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

namespace {

constexpr int Grain = 512; // frames per output, about 12 ms

SceUID GThread = -1;
int GPort = -1;
port::AudioRender GRender = nullptr;
void* GUser = nullptr;
std::atomic<bool> GRunning{ false };

int AudioThread(SceSize, void*)
{
    static float Mixed[Grain * 2];
    static short Out[2][Grain * 2];
    int Buffer = 0;
    VitaRegisterThread("audio out");
    // the voices' low passes and the reverb's feedback lines decay towards zero through the denormal range, where the
    // vfp is slow; flushed to zero they cost nothing
    VitaFlushDenormals();
    // every 10 s, how long mixing a grain takes against the grain's own length: a grain mixed late leaves a gap in
    // the output, which stretches every playing sound in real time while the game's timers run on
    unsigned long long MixTotal = 0, MixMax = 0, WindowStart = sceKernelGetProcessTimeWide();
    unsigned Grains = 0, Late = 0;
    const unsigned long long GrainUs = 1000000ull * Grain / 44100;
    while (GRunning.load())
    {
        const unsigned long long MixStart = sceKernelGetProcessTimeWide();
        GRender(Mixed, Grain, GUser);
        const unsigned long long MixUs = sceKernelGetProcessTimeWide() - MixStart;
        MixTotal += MixUs;
        MixMax = MixUs > MixMax ? MixUs : MixMax;
        Late += MixUs > GrainUs;
        if (++Grains >= 860)
        {
            const unsigned long long Now = sceKernelGetProcessTimeWide();
            VitaLog("audio mixer: %u grains in %.1f s (%.1f s of sound), mix %.2f ms average, %.2f ms longest, %u over the %.1f ms grain",
                Grains, (Now - WindowStart) / 1000000.0, Grains * GrainUs / 1000000.0, MixTotal / 1000.0 / Grains, MixMax / 1000.0, Late, GrainUs / 1000.0);
            MixTotal = MixMax = 0;
            Grains = Late = 0;
            WindowStart = Now;
        }
        for (int i = 0; i < Grain * 2; i++)
            Out[Buffer][i] = static_cast<short>(Mixed[i] * 32767.f);
        // blocks until the port can take more, which paces the thread
        sceAudioOutOutput(GPort, Out[Buffer]);
        Buffer ^= 1;
    }
    sceAudioOutOutput(GPort, nullptr);
    return 0;
}

}

bool port::StartAudio(int sampleRate, AudioRender render, void* user)
{
    GPort = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, Grain, sampleRate, SCE_AUDIO_OUT_MODE_STEREO);
    if (GPort < 0)
    {
        VitaLog("ERROR: VitaAudio: sceAudioOutOpenPort failed (0x%08x)", GPort);
        return false;
    }
    int Volume[2] = { SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB };
    sceAudioOutSetVolume(GPort, static_cast<SceAudioOutChannelFlag>(SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH), Volume);
    GRender = render;
    GUser = user;
    GRunning.store(true);
    // above the game thread, so the mixer is not starved by a busy frame, and off its core
    // core 0 only: on core 1 the mixer (higher priority) took the render thread's time and the game thread waited for it
    GThread = sceKernelCreateThread("audio", AudioThread, 0x10000100 - 10, 64 * 1024, 0, SCE_KERNEL_CPU_MASK_USER_0, nullptr);
    if (GThread < 0 || sceKernelStartThread(GThread, 0, nullptr) < 0)
    {
        VitaLog("ERROR: VitaAudio: audio thread failed (0x%08x)", GThread);
        GRunning.store(false);
        sceAudioOutReleasePort(GPort);
        GPort = -1;
        return false;
    }
    VitaLog("VitaAudio: output open at %d Hz", sampleRate);
    return true;
}

void port::StopAudio()
{
    if (GPort < 0)
        return;
    GRunning.store(false);
    if (GThread >= 0)
    {
        sceKernelWaitThreadEnd(GThread, nullptr, nullptr);
        sceKernelDeleteThread(GThread);
    }
    GThread = -1;
    sceAudioOutReleasePort(GPort);
    GPort = -1;
}
