// the windows host: the event loop, keyboard, mouse and game controllers through SDL2. it mirrors Mac/MacApp.mm.
// this file must not include Core.h or windows.h.
#define SDL_MAIN_HANDLED
#include <cmath>
#include <SDL.h>
#include <pthread.h>
#include <atomic>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <vector>
#include "PortApp.h"
#include "WinHost.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

using namespace port;

namespace {

int (*GGame)(int, char**);
int GArgc;
char** GArgv;
int GGameResult;
std::atomic<bool> GGameDone{false};
std::atomic<bool> GQuitRequested{false};
SDL_threadID GMainThread;

// ---- work the game thread hands to the thread that serves events ----

struct FMainJob
{
    void (*Fn)(void*);
    void* Arg;
    bool Done;
};
std::mutex GJobLock;
std::condition_variable GJobFinished;
std::deque<FMainJob*> GJobs;

void RunJobs()
{
    for (;;)
    {
        FMainJob* Job;
        {
            std::lock_guard<std::mutex> Guard(GJobLock);
            if (GJobs.empty())
                return;
            Job = GJobs.front();
            GJobs.pop_front();
        }
        Job->Fn(Job->Arg);
        {
            std::lock_guard<std::mutex> Guard(GJobLock);
            Job->Done = true;
        }
        GJobFinished.notify_all();
    }
}

// ---- keyboard ----

bool GKeys[SDL_NUM_SCANCODES];

// port: the keys' presses in order, as windows virtual key codes, for the pc bindings
std::mutex GKeyLock;
std::deque<port::KeyEvent> GKeyEvents;
std::deque<int> GTextChars;
std::atomic<bool> GMenuOpen{false};
std::atomic<bool> GRawKeys{false};
std::atomic<bool> GPointerHidden{false};
std::atomic<bool> GWantMouseLook{false};
float GMouseDX = 0.f, GMouseDY = 0.f;

int VirtualKey(SDL_Scancode Code)
{
    if (Code >= SDL_SCANCODE_A && Code <= SDL_SCANCODE_Z) return 0x41 + (Code - SDL_SCANCODE_A);
    if (Code >= SDL_SCANCODE_1 && Code <= SDL_SCANCODE_9) return 0x31 + (Code - SDL_SCANCODE_1);
    if (Code == SDL_SCANCODE_0) return 0x30;
    if (Code >= SDL_SCANCODE_F1 && Code <= SDL_SCANCODE_F12) return 0x70 + (Code - SDL_SCANCODE_F1);
    if (Code >= SDL_SCANCODE_KP_1 && Code <= SDL_SCANCODE_KP_9) return 0x61 + (Code - SDL_SCANCODE_KP_1);
    switch (Code)
    {
    case SDL_SCANCODE_KP_0: return 0x60;
    case SDL_SCANCODE_BACKSPACE: return 0x08;
    case SDL_SCANCODE_TAB: return 0x09;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return 0x0d;
    case SDL_SCANCODE_PAUSE: return 0x13;
    case SDL_SCANCODE_CAPSLOCK: return 0x14;
    case SDL_SCANCODE_ESCAPE: return 0x1b;
    case SDL_SCANCODE_SPACE: return 0x20;
    case SDL_SCANCODE_PAGEUP: return 0x21;
    case SDL_SCANCODE_PAGEDOWN: return 0x22;
    case SDL_SCANCODE_END: return 0x23;
    case SDL_SCANCODE_HOME: return 0x24;
    case SDL_SCANCODE_LEFT: return 0x25;
    case SDL_SCANCODE_UP: return 0x26;
    case SDL_SCANCODE_RIGHT: return 0x27;
    case SDL_SCANCODE_DOWN: return 0x28;
    case SDL_SCANCODE_INSERT: return 0x2d;
    case SDL_SCANCODE_DELETE: return 0x2e;
    case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT: return 0x10;
    case SDL_SCANCODE_LCTRL: case SDL_SCANCODE_RCTRL: return 0x11;
    case SDL_SCANCODE_LALT: case SDL_SCANCODE_RALT: return 0x12;
    case SDL_SCANCODE_SEMICOLON: return 0xba;
    case SDL_SCANCODE_EQUALS: return 0xbb;
    case SDL_SCANCODE_COMMA: return 0xbc;
    case SDL_SCANCODE_MINUS: return 0xbd;
    case SDL_SCANCODE_PERIOD: return 0xbe;
    case SDL_SCANCODE_SLASH: return 0xbf;
    case SDL_SCANCODE_GRAVE: return 0xc0;
    case SDL_SCANCODE_LEFTBRACKET: return 0xdb;
    case SDL_SCANCODE_BACKSLASH: return 0xdc;
    case SDL_SCANCODE_RIGHTBRACKET: return 0xdd;
    case SDL_SCANCODE_APOSTROPHE: return 0xde;
    default: return 0;
    }
}

// port: a key held when a menu opens (the Esc that opened it) is not the menu's until it has been let go
bool GKeyBlocked[SDL_NUM_SCANCODES];

bool Key(SDL_Scancode Code)
{
    return GKeys[Code] && !GKeyBlocked[Code];
}

// ---- mouse ----

std::mutex GMouseLock;
MouseState GMouse;
// buttons pressed since the game last read the mouse, so a click shorter than a frame is still seen once
int GMousePressed = 0;
float GImage[4] = {0.f, 0.f, 1.f, 1.f};
std::atomic<SDL_Window*> GWindow{nullptr};

void UpdatePointer(int WindowX, int WindowY)
{
    SDL_Window* Window = GWindow.load();
    int W = 0, H = 0;
    if (Window)
        SDL_GetWindowSize(Window, &W, &H);
    if (W <= 0 || H <= 0)
    {
        GMouse.Inside = false;
        return;
    }
    GMouse.X = (static_cast<float>(WindowX) / W - GImage[0]) / GImage[2];
    GMouse.Y = (static_cast<float>(WindowY) / H - GImage[1]) / GImage[3];
    GMouse.Inside = GMouse.X >= 0.f && GMouse.X < 1.f && GMouse.Y >= 0.f && GMouse.Y < 1.f;
}

int MouseBit(Uint8 Button)
{
    return Button == SDL_BUTTON_LEFT ? MOUSE_Left : Button == SDL_BUTTON_RIGHT ? MOUSE_Right : Button == SDL_BUTTON_MIDDLE ? MOUSE_Middle : 0;
}

// ---- controllers ----

constexpr int MaxPads = 4;
SDL_GameController* GController[MaxPads];
SDL_JoystickID GControllerId[MaxPads];
std::mutex GPadLock;
PadState GPads[MaxPads];

int16_t FlipStick(int16_t Value)
{
    return Value == -32768 ? 32767 : static_cast<int16_t>(-Value);
}

void OpenController(int DeviceIndex)
{
    if (!SDL_IsGameController(DeviceIndex))
        return;
    SDL_GameController* Controller = SDL_GameControllerOpen(DeviceIndex);
    if (!Controller)
        return;
    const SDL_JoystickID Id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(Controller));
    for (int i = 0; i < MaxPads; i++)
    {
        if (GController[i] && GControllerId[i] == Id)
        {
            // SDL hands back the handle it already gave
            return;
        }
    }
    // pad 0 is the keyboard and mouse together with the first controller. with DELTASQUAD_KEYBOARD_PLAYER1=1 pad 0 is the keyboard
    // and mouse alone and the controllers take pads 1 to 3, so a controller can be player 2 of a split screen
    static const bool KeyboardAlone = getenv("DELTASQUAD_KEYBOARD_PLAYER1") != nullptr && getenv("DELTASQUAD_KEYBOARD_PLAYER1")[0] != '0';
    for (int i = KeyboardAlone ? 1 : 0; i < MaxPads; i++)
    {
        if (!GController[i])
        {
            GController[i] = Controller;
            GControllerId[i] = Id;
            fprintf(stderr, "port: controller \"%s\" is pad %d%s\n", SDL_GameControllerName(Controller) ? SDL_GameControllerName(Controller) : "?", i,
                KeyboardAlone ? " (the keyboard and mouse are pad 0)" : (i == 0 ? " (with the keyboard and mouse)" : ""));
            return;
        }
    }
    SDL_GameControllerClose(Controller);
}

void CloseController(SDL_JoystickID Id)
{
    for (int i = 0; i < MaxPads; i++)
    {
        if (GController[i] && GControllerId[i] == Id)
        {
            // under the lock, since the game thread's SetRumble uses the handle
            std::lock_guard<std::mutex> Guard(GPadLock);
            SDL_GameControllerClose(GController[i]);
            GController[i] = nullptr;
            memset(&GPads[i], 0, sizeof(PadState));
        }
    }
}

// reads every controller; only the thread that serves events calls it
void PollControllers()
{
    for (int i = 0; i < MaxPads; i++)
    {
        SDL_GameController* C = GController[i];
        if (!C)
            continue;
        PadState State;
        memset(&State, 0, sizeof(State));
        auto Button = [&](SDL_GameControllerButton B) { return SDL_GameControllerGetButton(C, B) != 0; };
        State.Analog[PAD_A] = Button(SDL_CONTROLLER_BUTTON_A) ? 255 : 0;
        State.Analog[PAD_B] = Button(SDL_CONTROLLER_BUTTON_B) ? 255 : 0;
        State.Analog[PAD_X] = Button(SDL_CONTROLLER_BUTTON_X) ? 255 : 0;
        State.Analog[PAD_Y] = Button(SDL_CONTROLLER_BUTTON_Y) ? 255 : 0;
        // as on the mac: black is the right shoulder, white the left
        State.Analog[PAD_Black] = Button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) ? 255 : 0;
        State.Analog[PAD_White] = Button(SDL_CONTROLLER_BUTTON_LEFTSHOULDER) ? 255 : 0;
        State.Analog[PAD_LeftTrigger] = static_cast<uint8_t>(SDL_GameControllerGetAxis(C, SDL_CONTROLLER_AXIS_TRIGGERLEFT) >> 7);
        State.Analog[PAD_RightTrigger] = static_cast<uint8_t>(SDL_GameControllerGetAxis(C, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) >> 7);
        if (Button(SDL_CONTROLLER_BUTTON_DPAD_UP)) State.Digital |= PAD_DpadUp;
        if (Button(SDL_CONTROLLER_BUTTON_DPAD_DOWN)) State.Digital |= PAD_DpadDown;
        if (Button(SDL_CONTROLLER_BUTTON_DPAD_LEFT)) State.Digital |= PAD_DpadLeft;
        if (Button(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) State.Digital |= PAD_DpadRight;
        if (Button(SDL_CONTROLLER_BUTTON_START)) State.Digital |= PAD_Start;
        if (Button(SDL_CONTROLLER_BUTTON_BACK)) State.Digital |= PAD_Back;
        if (Button(SDL_CONTROLLER_BUTTON_LEFTSTICK)) State.Digital |= PAD_LeftThumb;
        if (Button(SDL_CONTROLLER_BUTTON_RIGHTSTICK)) State.Digital |= PAD_RightThumb;
        // SDL has down positive on the sticks, the xbox up
        State.LeftX = SDL_GameControllerGetAxis(C, SDL_CONTROLLER_AXIS_LEFTX);
        State.LeftY = FlipStick(SDL_GameControllerGetAxis(C, SDL_CONTROLLER_AXIS_LEFTY));
        State.RightX = SDL_GameControllerGetAxis(C, SDL_CONTROLLER_AXIS_RIGHTX);
        State.RightY = FlipStick(SDL_GameControllerGetAxis(C, SDL_CONTROLLER_AXIS_RIGHTY));
        std::lock_guard<std::mutex> Guard(GPadLock);
        GPads[i] = State;
    }
}

// ---- events ----

void HandleEvent(const SDL_Event& Event)
{
    switch (Event.type)
    {
    case SDL_QUIT:
        GQuitRequested = true;
        break;
    case SDL_KEYDOWN:
    case SDL_KEYUP:
        if (Event.key.keysym.scancode < SDL_NUM_SCANCODES)
        {
            GKeys[Event.key.keysym.scancode] = Event.type == SDL_KEYDOWN;
            if (Event.type == SDL_KEYUP)
                GKeyBlocked[Event.key.keysym.scancode] = false;
            // a held backspace repeats, so text can be deleted by holding it; no other key does
            const int Virtual = (Event.key.repeat && Event.key.keysym.scancode != SDL_SCANCODE_BACKSPACE) ? 0 : VirtualKey(Event.key.keysym.scancode);
            if (Virtual)
            {
                std::lock_guard<std::mutex> Guard(GKeyLock);
                if (GKeyEvents.size() < 256)
                    GKeyEvents.push_back({Virtual, Event.type == SDL_KEYDOWN});
            }
        }
        break;
    case SDL_TEXTINPUT:
    {
        // utf-8 to code points; the engine's text input takes Latin-1
        const unsigned char* Text = reinterpret_cast<const unsigned char*>(Event.text.text);
        std::lock_guard<std::mutex> Guard(GKeyLock);
        while (*Text)
        {
            int Code = *Text++;
            if (Code >= 0xc0 && *Text)
                Code = ((Code & 0x1f) << 6) | (*Text++ & 0x3f);
            else if (Code >= 0x80)
                continue;
            if (Code >= 0x20 && Code < 0x100 && GTextChars.size() < 256)
                GTextChars.push_back(Code);
        }
        break;
    }
    case SDL_WINDOWEVENT:
        // a key let go while another window had focus would otherwise stay held
        if (Event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
        {
            memset(GKeys, 0, sizeof(GKeys));
            memset(GKeyBlocked, 0, sizeof(GKeyBlocked));
            {
                // every held key lets go
                std::lock_guard<std::mutex> Guard(GKeyLock);
                for (int Virtual = 1; Virtual < 255; Virtual++)
                    GKeyEvents.push_back({Virtual, false});
            }
            std::lock_guard<std::mutex> Guard(GMouseLock);
            GMouse.Buttons = 0;
            GMousePressed = 0;
        }
        break;
    case SDL_MOUSEMOTION:
    {
        std::lock_guard<std::mutex> Guard(GMouseLock);
        UpdatePointer(Event.motion.x, Event.motion.y);
        GMouseDX += static_cast<float>(Event.motion.xrel);
        GMouseDY += static_cast<float>(Event.motion.yrel);
        break;
    }
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
    {
        std::lock_guard<std::mutex> Guard(GMouseLock);
        UpdatePointer(Event.button.x, Event.button.y);
        const int Bit = MouseBit(Event.button.button);
        // a press on the title bar or the bars beside the image is not the game's. in mouse look the pointer is hidden
        // and its position, which turning moves, means nothing: there every press is the game's (shots were lost
        // while that unseen position sat over the bars beside the image).
        if (Event.type == SDL_MOUSEBUTTONDOWN)
        {
            if (GMouse.Inside || SDL_GetRelativeMouseMode() == SDL_TRUE)
            {
                GMouse.Buttons |= Bit;
                GMousePressed |= Bit;
            }
        }
        else
            GMouse.Buttons &= ~Bit;
        break;
    }
    case SDL_MOUSEWHEEL:
    {
        std::lock_guard<std::mutex> Guard(GMouseLock);
        GMouse.Wheel += Event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -Event.wheel.y : Event.wheel.y;
        break;
    }
    case SDL_CONTROLLERDEVICEADDED:
        OpenController(Event.cdevice.which);
        break;
    case SDL_CONTROLLERDEVICEREMOVED:
        CloseController(Event.cdevice.which);
        break;
    default:
        break;
    }
}

void* GameThread(void*)
{
    // the engine reports fatal errors by throwing a message string; without this catch the
    // program is killed by std::terminate and the message is lost
    try
    {
        GGameResult = GGame(GArgc, GArgv);
    }
    catch (const char* Message)
    {
        fprintf(stderr, "FATAL ERROR: %s\n", Message ? Message : "(no message)");
        fflush(stderr);
        GGameResult = 1;
    }
    catch (...)
    {
        fprintf(stderr, "FATAL ERROR: unknown exception on the game thread\n");
        fflush(stderr);
        GGameResult = 1;
    }
    GGameDone = true;
    return nullptr;
}

// dev aid: a crash says so on stderr, since a console window closes with the program
void CrashHandler(int Signal)
{
    fprintf(stderr, "crash: signal %d\n", Signal);
    fflush(stderr);
    signal(Signal, SIG_DFL);
    raise(Signal);
}

// dev aid: fatal Windows exceptions (access violation, stack overflow, ...) never reach signal() on every path, so say
// what happened and where. the addresses can be resolved with: addr2line -f -e deltasquad.exe <address - base + 0x140000000>
LONG WINAPI FatalFilter(EXCEPTION_POINTERS* Info)
{
    const DWORD Code = Info->ExceptionRecord->ExceptionCode;
    fprintf(stderr, "FATAL EXCEPTION %08lx at %p (exe base %p)\n", (unsigned long)Code, Info->ExceptionRecord->ExceptionAddress,
            (void*)GetModuleHandleA(nullptr));
    if (Code == EXCEPTION_ACCESS_VIOLATION && Info->ExceptionRecord->NumberParameters >= 2)
        fprintf(stderr, "  access violation: %s address %p\n", Info->ExceptionRecord->ExceptionInformation[0] ? "writing" : "reading",
                (void*)Info->ExceptionRecord->ExceptionInformation[1]);
    void* Frames[48];
    const USHORT Count = CaptureStackBackTrace(0, 48, Frames, nullptr);
    for (USHORT i = 0; i < Count; i++)
        fprintf(stderr, "  frame %u: %p\n", (unsigned)i, Frames[i]);
    fflush(stderr);
    return EXCEPTION_CONTINUE_SEARCH;
}

}

void port::win::RunOnMainThread(void (*fn)(void*), void* arg)
{
    if (SDL_ThreadID() == GMainThread)
    {
        fn(arg);
        return;
    }
    FMainJob Job{fn, arg, false};
    std::unique_lock<std::mutex> Lock(GJobLock);
    GJobs.push_back(&Job);
    GJobFinished.wait(Lock, [&] { return Job.Done; });
}

void port::win::SetWindow(SDL_Window* window)
{
    GWindow = window;
}

SDL_Window* port::win::GetWindow()
{
    return GWindow;
}

void port::win::SetImageRect(float left, float top, float width, float height)
{
    std::lock_guard<std::mutex> Guard(GMouseLock);
    GImage[0] = left;
    GImage[1] = top;
    GImage[2] = width > 0.f ? width : 1.f;
    GImage[3] = height > 0.f ? height : 1.f;
}

bool port::QuitRequested()
{
    return GQuitRequested;
}

const char* port::IniName()
{
    return "WinPort.ini";
}

const char* port::SettingsName()
{
    return "PortSettings.ini";
}

void port::DefaultResolution(int& width, int& height)
{
    width = 640;
    height = 480;
}

const char* port::DefaultAspect()
{
    return "4:3";
}

const char* port::ButtonIconFolder()
{
    return nullptr;
}

void port::PinWorkerThread() {}

// DELTASQUAD_FIXED_STEP holds the step in seconds
float port::FixedStep()
{
    const char* Step = getenv("DELTASQUAD_FIXED_STEP");
    return Step ? static_cast<float>(atof(Step)) : 0.f;
}

const char* port::ButtonKeyName(int key)
{
    return nullptr;
}

const char* port::ButtonIconNote(int key)
{
    return nullptr;
}

// the look stick: a round dead zone, then a smooth curve with no ramp over time, so the same push turns the view at the
// same speed however long it is held (the xbox's own response speeds up while the stick is held at the edge)
bool port::LookResponse(float stickX, float stickY, float seconds, float& lookX, float& lookY)
{
    const float Magnitude = sqrtf(stickX * stickX + stickY * stickY);
    const float DeadZone = 0.12f;
    if (Magnitude <= DeadZone)
    {
        lookX = lookY = 0.f;
        return true;
    }
    float Scaled = (Magnitude - DeadZone) / (1.f - DeadZone);
    if (Scaled > 1.f)
        Scaled = 1.f;
    const float Gain = powf(Scaled, 1.4f) / Magnitude;
    lookX = stickX * Gain;
    lookY = stickY * Gain;
    return true;
}

bool port::AimAssist(float& coneScale, float& slowdown, float& pullRate, float& pullDegrees)
{
    return false;
}

const char* port::ConsoleName()
{
    return nullptr;
}

bool port::HasPointer()
{
    return true;
}

void port::SetPointerHidden(bool Hidden)
{
    GPointerHidden = Hidden;
}

void port::SetRawKeys(bool Raw)
{
    GRawKeys = Raw;
}

void port::SetRumble(int Index, unsigned Low, unsigned High, unsigned Milliseconds)
{
    if (Index < 0 || Index >= MaxPads)
        return;
    static bool Reported[MaxPads];
    std::lock_guard<std::mutex> Guard(GPadLock);
    if (!GController[Index])
        return;
    if (SDL_GameControllerRumble(GController[Index], static_cast<Uint16>(Low > 65535 ? 65535 : Low),
            static_cast<Uint16>(High > 65535 ? 65535 : High), Milliseconds) != 0 && !Reported[Index] && (Low || High))
    {
        // a pad with no motors, or a driver that refuses, says so once
        Reported[Index] = true;
        fprintf(stderr, "port: pad %d has no rumble (%s)\n", Index, SDL_GetError());
    }
}

bool port::ControllerActive(int Index)
{
    if (Index < 0 || Index >= MaxPads)
        return false;
    PadState State;
    {
        std::lock_guard<std::mutex> Guard(GPadLock);
        State = GPads[Index];
    }
    if (State.Digital != 0)
        return true;
    for (int i = 0; i < 8; i++)
    {
        if (State.Analog[i] > 40)
            return true;
    }
    return abs((int)State.LeftX) > 12000 || abs((int)State.LeftY) > 12000 || abs((int)State.RightX) > 12000 || abs((int)State.RightY) > 12000;
}

void port::SetMenuOpen(bool Open)
{
    if (Open && !GMenuOpen)
        memcpy(GKeyBlocked, GKeys, sizeof(GKeyBlocked));
    GMenuOpen = Open;
}

int port::ReadKeyEvents(KeyEvent* Events, int Max)
{
    std::lock_guard<std::mutex> Guard(GKeyLock);
    int Count = 0;
    while (Count < Max && !GKeyEvents.empty())
    {
        Events[Count++] = GKeyEvents.front();
        GKeyEvents.pop_front();
    }
    return Count;
}

int port::ReadTextChars(int* Chars, int Max)
{
    std::lock_guard<std::mutex> Guard(GKeyLock);
    int Count = 0;
    while (Count < Max && !GTextChars.empty())
    {
        Chars[Count++] = GTextChars.front();
        GTextChars.pop_front();
    }
    return Count;
}

bool port::KeyboardHeld()
{
    for (int i = 0; i < SDL_NUM_SCANCODES; i++)
    {
        if (GKeys[i])
            return true;
    }
    return false;
}

void port::ReadMouseDelta(float* DX, float* DY)
{
    std::lock_guard<std::mutex> Guard(GMouseLock);
    *DX = GMouseDX;
    *DY = GMouseDY;
    GMouseDX = GMouseDY = 0.f;
}

void port::SetMouseLook(bool On)
{
    GWantMouseLook = On;
}

void port::ReadMouse(MouseState* State)
{
    std::lock_guard<std::mutex> Guard(GMouseLock);
    *State = GMouse;
    // a press let go before this read still shows as down once; the release comes on the next read
    State->Buttons |= GMousePressed;
    GMousePressed = 0;
    GMouse.Wheel = 0;
}

bool port::PadConnected(int Index)
{
    if (Index == 0)
        return true;
    return Index > 0 && Index < MaxPads && GController[Index] != nullptr;
}

// pad 0 is the keyboard together with the first controller; the other pads are the next controllers
void port::ReadPad(int Index, PadState* State)
{
    memset(State, 0, sizeof(*State));
    if (Index < 0 || Index >= MaxPads)
        return;
    {
        std::lock_guard<std::mutex> Guard(GPadLock);
        *State = GPads[Index];
    }
    if (Index != 0)
        return;

    // port: with no menu open the keys go to the game as pc keys (ReadKeyEvents); the pad keeps the keyboard for menus
    if (!GMenuOpen || GRawKeys)
        return;

    static const struct { SDL_Scancode Key; int Analog; } AnalogKeys[] = {
        {SDL_SCANCODE_SPACE, PAD_A}, {SDL_SCANCODE_Q, PAD_B}, {SDL_SCANCODE_E, PAD_X}, {SDL_SCANCODE_R, PAD_Y},
        {SDL_SCANCODE_TAB, PAD_Black}, {SDL_SCANCODE_T, PAD_White}, {SDL_SCANCODE_G, PAD_LeftTrigger}, {SDL_SCANCODE_F, PAD_RightTrigger},
    };
    for (const auto& Map : AnalogKeys)
    {
        if (Key(Map.Key))
            State->Analog[Map.Analog] = 255;
    }
    static const struct { SDL_Scancode Key; int Bit; } DigitalKeys[] = {
        {SDL_SCANCODE_I, PAD_DpadUp}, {SDL_SCANCODE_K, PAD_DpadDown}, {SDL_SCANCODE_J, PAD_DpadLeft}, {SDL_SCANCODE_L, PAD_DpadRight},
        // the arrow keys move through the menus like the pad's d-pad
        {SDL_SCANCODE_UP, PAD_DpadUp}, {SDL_SCANCODE_DOWN, PAD_DpadDown}, {SDL_SCANCODE_LEFT, PAD_DpadLeft}, {SDL_SCANCODE_RIGHT, PAD_DpadRight},
        {SDL_SCANCODE_RETURN, PAD_Start}, {SDL_SCANCODE_KP_ENTER, PAD_Start}, {SDL_SCANCODE_ESCAPE, PAD_Back},
        {SDL_SCANCODE_LSHIFT, PAD_LeftThumb}, {SDL_SCANCODE_Z, PAD_RightThumb},
    };
    for (const auto& Map : DigitalKeys)
    {
        if (Key(Map.Key))
            State->Digital |= Map.Bit;
    }
    if (Key(SDL_SCANCODE_W)) State->LeftY = 32767;
    if (Key(SDL_SCANCODE_S)) State->LeftY = -32768;
    if (Key(SDL_SCANCODE_D)) State->LeftX = 32767;
    if (Key(SDL_SCANCODE_A)) State->LeftX = -32768;
}

int port::RunApp(int (*game)(int, char**), int argc, char** argv)
{
    // unbuffered, so the last lines reach the log file even when the program dies
    setvbuf(stdout, nullptr, _IONBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
    SetUnhandledExceptionFilter(FatalFilter);
    SetErrorMode(SEM_FAILCRITICALERRORS);
    atexit([] { fprintf(stderr, "process exit\n"); fflush(stderr); });
    signal(SIGSEGV, CrashHandler);
    signal(SIGILL, CrashHandler);
    signal(SIGFPE, CrashHandler);
    // started from Explorer there is no BASEDIR=: the game folder is looked for next to the exe, as game/System/ and then
    // System/, wherever WinPort.ini is
    static std::string BaseArg;
    static std::vector<char*> ArgStorage;
    bool bHasBase = false;
    for (int i = 1; i < argc; i++)
    {
        if (strncmp(argv[i], "BASEDIR=", 8) == 0)
            bHasBase = true;
    }
    if (!bHasBase)
    {
        if (char* Base = SDL_GetBasePath())
        {
            const std::string Directory = Base;
            SDL_free(Base);
            for (const char* Sub : { "game/System/", "System/" })
            {
                std::string Candidate = Directory + Sub;
                if (FILE* Ini = fopen((Candidate + "WinPort.ini").c_str(), "rb"))
                {
                    fclose(Ini);
                    BaseArg = "BASEDIR=" + Candidate;
                    break;
                }
            }
        }
        if (!BaseArg.empty())
        {
            ArgStorage.assign(argv, argv + argc);
            ArgStorage.push_back(&BaseArg[0]);
            ArgStorage.push_back(nullptr);
            argv = ArgStorage.data();
            argc++;
        }
    }
    GGame = game;
    GArgc = argc;
    GArgv = argv;

    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    // without this, windows stretches the window's picture on a high resolution screen and blurs it. the hint alone is read only by SDL 2.24
    // and newer, so an older SDL left the game unaware: on a 2880x1620 laptop at 175% the full screen was a 1646x926 swap chain that windows
    // blew up, and the world was drawn at the game's resolution and then shrunk into it. the process is made aware here itself, before SDL starts
    SDL_SetHint("SDL_WINDOWS_DPI_AWARENESS", "permonitorv2");
    if (HMODULE User = GetModuleHandleA("user32.dll"))
    {
        typedef BOOL(WINAPI * FSetContext)(HANDLE);
        typedef BOOL(WINAPI * FSetAware)();
        const FSetContext SetContext = reinterpret_cast<FSetContext>(reinterpret_cast<void*>(GetProcAddress(User, "SetProcessDpiAwarenessContext")));
        // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 is (HANDLE)-4 (windows 10 1703 and later); older windows takes the plain system aware call
        if (!SetContext || !SetContext(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4))))
        {
            const FSetAware SetAware = reinterpret_cast<FSetAware>(reinterpret_cast<void*>(GetProcAddress(User, "SetProcessDPIAware")));
            if (SetAware)
                SetAware();
        }
    }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0)
    {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    GMainThread = SDL_ThreadID();

    // the game runs on its own thread with a large stack, as on the mac, while this thread serves the window
    pthread_attr_t Attr;
    pthread_attr_init(&Attr);
    pthread_attr_setstacksize(&Attr, 64 * 1024 * 1024);
    pthread_t Thread;
    if (pthread_create(&Thread, &Attr, GameThread, nullptr) != 0)
    {
        fprintf(stderr, "could not start the game thread\n");
        SDL_Quit();
        return 1;
    }

    while (!GGameDone)
    {
        SDL_Event Event;
        if (SDL_WaitEventTimeout(&Event, 2))
        {
            HandleEvent(Event);
            while (SDL_PollEvent(&Event))
                HandleEvent(Event);
        }
        RunJobs();
        PollControllers();
        // the pointer is hidden while a controller drives the menus; only this thread may change it
        {
            const int Want = GPointerHidden ? SDL_DISABLE : SDL_ENABLE;
            if (SDL_ShowCursor(SDL_QUERY) != Want)
                SDL_ShowCursor(Want);
        }
        {
            // relative mode hides the pointer and reports unlimited movement; only the thread with the window may set it
            const bool Want = GWantMouseLook && !GMenuOpen;
            if (Want != (SDL_GetRelativeMouseMode() == SDL_TRUE))
            {
                const int Result = SDL_SetRelativeMouseMode(Want ? SDL_TRUE : SDL_FALSE);
                fprintf(stderr, "PortInput: relative mouse %d (result %d)\n", Want ? 1 : 0, Result);
            }
        }
    }
    pthread_join(Thread, nullptr);

    for (int i = 0; i < MaxPads; i++)
    {
        if (GController[i])
            SDL_GameControllerClose(GController[i]);
    }
    SDL_Quit();
    return GGameResult;
}
