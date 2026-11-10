#import <Cocoa/Cocoa.h>
#import <GameController/GameController.h>
#include <execinfo.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "PortApp.h"

using namespace port;

namespace {

int (*GGame)(int, char**);
int GArgc;
char** GArgv;
NSDate* GStartTime;
volatile bool GKeys[128];
std::atomic<bool> GQuitRequested{false};

void* GameThread(void*)
{
    exit(GGame(GArgc, GArgv));
    return nullptr;
}

void InstallKeyMonitor()
{
    NSEventMask Mask = NSEventMaskKeyDown | NSEventMaskKeyUp | NSEventMaskFlagsChanged;
    [NSEvent addLocalMonitorForEventsMatchingMask:Mask handler:^NSEvent*(NSEvent* Event) {
        const unsigned short Code = Event.keyCode;
        if (Code >= 128)
            return Event;
        if (Event.type == NSEventTypeFlagsChanged)
        {
            if (Code == 56)
                GKeys[Code] = (Event.modifierFlags & NSEventModifierFlagShift) != 0;
            return Event;
        }
        // command key shortcuts stay with the system
        if (Event.modifierFlags & NSEventModifierFlagCommand)
            return Event;
        GKeys[Code] = Event.type == NSEventTypeKeyDown;
        return nil;
    }];
}

// dev aid: DELTASQUAD_PAD_SEQ="a@5-5.2,ly+@10-14" holds a control between two times in seconds. a "1:" prefix
// sends it to pad 1 instead of pad 0, and a pad named this way counts as connected.
struct FSeqItem
{
    std::string Name;
    double Start, End;
    int Pad;
};

const std::vector<FSeqItem>& PadSequence()
{
    static const std::vector<FSeqItem> Items = [] {
        std::vector<FSeqItem> Out;
        const char* Text = getenv("DELTASQUAD_PAD_SEQ");
        std::string Rest = Text ? Text : "";
        while (!Rest.empty())
        {
            const size_t Comma = Rest.find(',');
            const std::string Item = Rest.substr(0, Comma);
            Rest = Comma == std::string::npos ? "" : Rest.substr(Comma + 1);
            std::string Body = Item;
            int Pad = 0;
            if (Body.size() > 2 && Body[1] == ':' && Body[0] >= '0' && Body[0] <= '3')
            {
                Pad = Body[0] - '0';
                Body = Body.substr(2);
            }
            const size_t At = Body.find('@');
            const size_t Dash = Body.find('-', At);
            if (At != std::string::npos && Dash != std::string::npos)
                Out.push_back({Body.substr(0, At), atof(Body.c_str() + At + 1), atof(Body.c_str() + Dash + 1), Pad});
        }
        return Out;
    }();
    return Items;
}

void Press(PadState* State, const std::string& Name)
{
    static const char* const Analog[] = {"a", "b", "x", "y", "black", "white", "lt", "rt"};
    for (int i = 0; i < 8; i++)
    {
        if (Name == Analog[i])
            State->Analog[i] = 255;
    }
    if (Name == "start") State->Digital |= PAD_Start;
    if (Name == "back") State->Digital |= PAD_Back;
    if (Name == "up") State->Digital |= PAD_DpadUp;
    if (Name == "down") State->Digital |= PAD_DpadDown;
    if (Name == "left") State->Digital |= PAD_DpadLeft;
    if (Name == "right") State->Digital |= PAD_DpadRight;
    if (Name == "lx+") State->LeftX = 32767;
    if (Name == "lx-") State->LeftX = -32768;
    if (Name == "ly+") State->LeftY = 32767;
    if (Name == "ly-") State->LeftY = -32768;
    if (Name == "rx+") State->RightX = 32767;
    if (Name == "rx-") State->RightX = -32768;
    if (Name == "ry+") State->RightY = 32767;
    if (Name == "ry-") State->RightY = -32768;
}

int16_t StickValue(float Value)
{
    return static_cast<int16_t>(Value < 0.f ? Value * 32768.f : Value * 32767.f);
}

}

// appkit's own terminate would run static destructors under the running game thread
@interface FAppDelegate : NSObject <NSApplicationDelegate>
@end

@implementation FAppDelegate
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)Sender
{
    GQuitRequested = true;
    return NSTerminateCancel;
}
@end

bool port::QuitRequested()
{
    return GQuitRequested;
}

// dev aid: a crash prints its stack to stderr, since the system does not always write a report
static void CrashHandler(int Signal)
{
    void* Frames[64];
    const int Count = backtrace(Frames, 64);
    const char Header[] = "crash backtrace:\n";
    write(STDERR_FILENO, Header, sizeof(Header) - 1);
    backtrace_symbols_fd(Frames, Count, STDERR_FILENO);
    signal(Signal, SIG_DFL);
    raise(Signal);
}

int port::RunApp(int (*game)(int, char**), int argc, char** argv)
{
#if !__has_feature(address_sanitizer)
    // asan reports these itself
    signal(SIGSEGV, CrashHandler);
    signal(SIGBUS, CrashHandler);
#endif
    GGame = game;
    GArgc = argc;
    GArgv = argv;
    GStartTime = [NSDate date];

    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    static FAppDelegate* Delegate = [[FAppDelegate alloc] init];
    NSApp.delegate = Delegate;
    InstallKeyMonitor();

    pthread_attr_t Attr;
    pthread_attr_init(&Attr);
    pthread_attr_setstacksize(&Attr, 64 * 1024 * 1024);
    pthread_t Thread;
    pthread_create(&Thread, &Attr, GameThread, nullptr);

    [NSApp run];
    return 0;
}

bool port::PadConnected(int Index)
{
    if (Index == 0)
        return true;
    if (Index < 0 || Index >= 4)
        return false;
    if (Index < static_cast<int>(GCController.controllers.count))
        return true;
    for (const FSeqItem& Item : PadSequence())
    {
        if (Item.Pad == Index)
            return true;
    }
    return false;
}

// pad 0 is the keyboard together with the first controller; the other pads are the next controllers
void port::ReadPad(int Index, PadState* State)
{
    memset(State, 0, sizeof(*State));

    NSArray<GCController*>* Controllers = GCController.controllers;
    GCController* Controller = Index >= 0 && Index < static_cast<int>(Controllers.count) ? Controllers[Index] : nil;
    if (GCExtendedGamepad* Pad = Controller.extendedGamepad)
    {
        State->Analog[PAD_A] = Pad.buttonA.value * 255.f;
        State->Analog[PAD_B] = Pad.buttonB.value * 255.f;
        State->Analog[PAD_X] = Pad.buttonX.value * 255.f;
        State->Analog[PAD_Y] = Pad.buttonY.value * 255.f;
        State->Analog[PAD_Black] = Pad.rightShoulder.value * 255.f;
        State->Analog[PAD_White] = Pad.leftShoulder.value * 255.f;
        State->Analog[PAD_LeftTrigger] = Pad.leftTrigger.value * 255.f;
        State->Analog[PAD_RightTrigger] = Pad.rightTrigger.value * 255.f;
        if (Pad.dpad.up.pressed) State->Digital |= PAD_DpadUp;
        if (Pad.dpad.down.pressed) State->Digital |= PAD_DpadDown;
        if (Pad.dpad.left.pressed) State->Digital |= PAD_DpadLeft;
        if (Pad.dpad.right.pressed) State->Digital |= PAD_DpadRight;
        if (Pad.buttonMenu.pressed) State->Digital |= PAD_Start;
        if (Pad.buttonOptions.pressed) State->Digital |= PAD_Back;
        if (Pad.leftThumbstickButton.pressed) State->Digital |= PAD_LeftThumb;
        if (Pad.rightThumbstickButton.pressed) State->Digital |= PAD_RightThumb;
        State->LeftX = StickValue(Pad.leftThumbstick.xAxis.value);
        State->LeftY = StickValue(Pad.leftThumbstick.yAxis.value);
        State->RightX = StickValue(Pad.rightThumbstick.xAxis.value);
        State->RightY = StickValue(Pad.rightThumbstick.yAxis.value);
    }

    const double Now = -[GStartTime timeIntervalSinceNow];
    for (const FSeqItem& Item : PadSequence())
    {
        if (Item.Pad == Index && Now >= Item.Start && Now < Item.End)
            Press(State, Item.Name);
    }
    if (Index != 0)
        return;

    static const struct { int Key; int Analog; } AnalogKeys[] = {
        {49, PAD_A}, {12, PAD_B}, {14, PAD_X}, {15, PAD_Y}, {48, PAD_Black}, {17, PAD_White}, {5, PAD_LeftTrigger}, {3, PAD_RightTrigger},
    };
    for (const auto& Map : AnalogKeys)
    {
        if (GKeys[Map.Key])
            State->Analog[Map.Analog] = 255;
    }
    static const struct { int Key; int Bit; } DigitalKeys[] = {
        {34, PAD_DpadUp}, {40, PAD_DpadDown}, {38, PAD_DpadLeft}, {37, PAD_DpadRight},
        {36, PAD_Start}, {53, PAD_Back}, {56, PAD_LeftThumb}, {6, PAD_RightThumb},
    };
    for (const auto& Map : DigitalKeys)
    {
        if (GKeys[Map.Key])
            State->Digital |= Map.Bit;
    }
    if (GKeys[13]) State->LeftY = 32767;
    if (GKeys[1]) State->LeftY = -32768;
    if (GKeys[2]) State->LeftX = 32767;
    if (GKeys[0]) State->LeftX = -32768;
    if (GKeys[126]) State->RightY = 32767;
    if (GKeys[125]) State->RightY = -32768;
    if (GKeys[124]) State->RightX = 32767;
    if (GKeys[123]) State->RightX = -32768;
}
