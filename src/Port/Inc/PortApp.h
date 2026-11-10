// what the launcher and viewport need from the host. every port implements this.
#pragma once

#include <cstdint>

namespace port {

// runs the game on its own thread while the calling thread serves the host's event loop. returns the game's result.
int RunApp(int (*game)(int, char**), int argc, char** argv);

// bits of PadState::Digital, in xbox order
enum PadDigital
{
    PAD_DpadUp = 1,
    PAD_DpadDown = 2,
    PAD_DpadLeft = 4,
    PAD_DpadRight = 8,
    PAD_Start = 16,
    PAD_Back = 32,
    PAD_LeftThumb = 64,
    PAD_RightThumb = 128,
};

// indices of PadState::Analog, in xbox order
enum PadAnalog
{
    PAD_A,
    PAD_B,
    PAD_X,
    PAD_Y,
    PAD_Black,
    PAD_White,
    PAD_LeftTrigger,
    PAD_RightTrigger,
};

struct PadState
{
    uint8_t Analog[8];
    uint8_t Digital;
    int16_t LeftX, LeftY, RightX, RightY;
};

// pads 0 to 3. pad 0 always exists, since the keyboard is part of it.
void ReadPad(int index, PadState* state);
bool PadConnected(int index);

// true once the host has asked the app to quit. the game thread polls it and shuts down the normal way.
bool QuitRequested();

}
