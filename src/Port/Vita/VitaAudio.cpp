// the vita's sound output. none yet: the mixer runs without a host and logs that there is no output.
#include "PortAudio.h"

bool port::StartAudio(int sampleRate, AudioRender render, void* user)
{
    return false;
}

void port::StopAudio()
{
}
