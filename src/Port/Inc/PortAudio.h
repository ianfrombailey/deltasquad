// the sound output the game's mixer feeds. every port implements this.
#pragma once

namespace port {

// fills frames of interleaved float, AudioChannels() samples a frame. called on the host's audio thread.
using AudioRender = void (*)(float* samples, int frames, void* user);

// channels is 2, 6 (5.1) or 8 (7.1), in the order front left, front right, centre, lfe, back left, back right, side left,
// side right. AudioChannels() is what the device took, 2 when it refused the rest.
bool StartAudio(int sampleRate, int channels, AudioRender render, void* user);
int AudioChannels();
void StopAudio();

}
