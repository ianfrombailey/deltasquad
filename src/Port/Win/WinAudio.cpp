// sound output through SDL2's audio device. mirrors Mac/MacAudio.cpp. SDL is started by RunApp in WinApp.cpp.
// this file must not include Core.h or windows.h.
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include "PortAudio.h"

namespace port {

static SDL_AudioDeviceID GDevice;
static AudioRender GRender;
static void* GUser;
static int GChannels = 2;

// length is in bytes; a frame is one 32 bit float a channel
static void SDLCALL AudioCallback(void*, Uint8* stream, int length)
{
    GRender(reinterpret_cast<float*>(stream), length / (4 * GChannels), GUser);
}

bool StartAudio(int sampleRate, int channels, AudioRender render, void* user)
{
    if (GDevice)
        return true;
    GRender = render;
    GUser = user;

    SDL_AudioSpec Want = {};
    Want.freq = sampleRate;
    Want.format = AUDIO_F32SYS;
    Want.channels = (channels == 6 || channels == 8) ? channels : 2;
    GChannels = Want.channels;
    Want.samples = 1024;
    Want.callback = AudioCallback;
    SDL_AudioSpec Have = {};
    // no changes allowed: SDL converts to what the device wants, and the mixer keeps its format
    GDevice = SDL_OpenAudioDevice(nullptr, 0, &Want, &Have, 0);
    if (!GDevice && Want.channels != 2)
    {
        // no surround device: back to stereo
        Want.channels = 2;
        GChannels = 2;
        GDevice = SDL_OpenAudioDevice(nullptr, 0, &Want, &Have, 0);
    }
    if (!GDevice)
        return false;
    SDL_PauseAudioDevice(GDevice, 0);
    return true;
}

int AudioChannels()
{
    return GChannels;
}

void StopAudio()
{
    if (!GDevice)
        return;
    SDL_CloseAudioDevice(GDevice);
    GDevice = 0;
}

}
