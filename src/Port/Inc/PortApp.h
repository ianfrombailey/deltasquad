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
// whether a menu is open; the vita leaves its rear touch pad out of the pad then
void SetMenuOpen(bool open);
// port: whether the open menu wants real key presses (a key being bound), not the keyboard standing in for the pad
void SetRawKeys(bool raw);
// port: hides the host pointer while a controller is being used (the host shows it again for the mouse)
void SetPointerHidden(bool hidden);
// port: whether a real controller (not the keyboard standing in for pad 0) is pressed or pushed now
bool ControllerActive(int index);
// port: runs a pad's rumble motors, low (heavy) and high (light) from 0 to 65535, for at most the given milliseconds. The host stops them
// then, so a game that stalls does not leave a pad buzzing; the caller sends again to keep them going, and 0 and 0 stops them.
// Hosts with no rumble ignore it.
void SetRumble(int index, unsigned low, unsigned high, unsigned milliseconds);

// bits of MouseState::Buttons
enum MouseButton
{
    MOUSE_Left = 1,
    MOUSE_Right = 2,
    MOUSE_Middle = 4,
};

struct MouseState
{
    // 0 to 1 across the drawn game image, from its top left
    float X, Y;
    int Buttons;
    // wheel notches since the last read, away from the user positive
    int Wheel;
    // false while the pointer is outside the game image
    bool Inside;
};

// the host pointer. the wheel count is taken by the read, so one caller reads it each frame.
void ReadMouse(MouseState* state);
// whether the host has a pointer; without one the menus run the xbox way, with no windows mouse
bool HasPointer();

// port: raw host keys for the pc bindings. Key is the windows virtual key code, which is also the engine's key number.
struct KeyEvent
{
    int Key;
    bool Down;
};
// takes the key presses and releases since the last call; returns how many were written. hosts without a keyboard give 0.
int ReadKeyEvents(KeyEvent* events, int max);
// takes the typed characters (Latin-1 code points, as typing produces them) since the last call; returns how many were written
int ReadTextChars(int* chars, int max);
// whether any keyboard key is held
bool KeyboardHeld();
// the mouse's movement in pixels since the last call (right and down positive); hosts without a mouse give 0
void ReadMouseDelta(float* dx, float* dy);
// asks the host to capture the mouse for looking around, or to give it back for menus
void SetMouseLook(bool on);

// true once the host has asked the app to quit. the game thread polls it and shuts down the normal way.
bool QuitRequested();

// the port's ini in the System folder, written by tools/make_port_ini.py
const char* IniName();

// the video settings file in the System folder, and the size the game draws at until one is saved
const char* SettingsName();
void DefaultResolution(int& width, int& height);
// the aspect ratio the video options start at, as the menu names it ("4:3", "16:9")
const char* DefaultAspect();

// the folder under PortSystem/Buttons whose pictures replace the xbox button icons, written by
// tools/make_button_icons.py; null keeps the xbox icons
const char* ButtonIconFolder();
// the name a button prompt prints for a pad key (206 to 215) that has no picture; null keeps the xbox's key name
const char* ButtonKeyName(int key);
// text a button prompt prints after a key's picture when the picture alone does not say which button; null for none
const char* ButtonIconNote(int key);
// aim help on top of the xbox's: auto aim cone scale, turn slowdown over enemies, and the pull towards an enemy near the
// crosshair (share of the gap per second, cone in degrees). false keeps the xbox's
bool AimAssist(float& coneScale, float& slowdown, float& pullRate, float& pullDegrees);
// the host's own right stick response: from the stick (each axis -1 to 1, up positive) and the frame's seconds, the look
// rates (-1 to 1) that the game's sensitivity then scales. false keeps the xbox's curve and its ramp to full speed.
bool LookResponse(float stickX, float stickY, float seconds, float& lookX, float& lookY);
// the console name on-screen text shows in place of "Xbox"; null keeps the xbox's text
const char* ConsoleName();

// called first on a helper thread (the audio stream loader) to keep it off the game thread's core
void PinWorkerThread();

// a dev option: seconds every frame steps the game by, for runs that draw the same frames; 0 for real time
float FixedStep();

}
