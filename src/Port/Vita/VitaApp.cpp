// the vita host: the game thread, the pad, and the launch arguments.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <pthread.h>
#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/touch.h>
#include "PortApp.h"

// the newlib heap holds every game allocation, and the game thread's stack is made below
extern "C" {
unsigned int _newlib_heap_size_user = 256 * 1024 * 1024;
unsigned int _pthread_stack_default_user = 1024 * 1024;
}

namespace {

// where the game's files go on the memory card: System, Maps and the rest, as on the disc
const char* const GameRoot = "ux0:data/deltasquad/";

int (*GGame)(int, char**);
std::vector<std::string> GArgs;

void* GameThread(void*)
{
    // the game thread has core 2 to itself; a thread can only change its own affinity once running
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_2);
    // newlib gives each thread its own stdout, so the log is made line buffered here too
    setvbuf(stdout, nullptr, _IOLBF, 0);
    std::vector<char*> Argv;
    for (std::string& Arg : GArgs)
        Argv.push_back(&Arg[0]);
    Argv.push_back(nullptr);
    GGame(static_cast<int>(Argv.size()) - 1, Argv.data());
    return nullptr;
}

// dev aid: padseq.txt beside the game's folders holds one line like "a@5-5.2,ly+@10-14", each control held between
// two times in seconds from the start, as DELTASQUAD_PAD_SEQ does on the mac
struct FSeqItem
{
    std::string Name;
    double Start, End;
};

const std::vector<FSeqItem>& PadSequence()
{
    static const std::vector<FSeqItem> Items = [] {
        std::vector<FSeqItem> Out;
        std::string Rest;
        if (FILE* File = fopen((std::string(GameRoot) + "padseq.txt").c_str(), "rb"))
        {
            char Line[2048] = "";
            if (fgets(Line, sizeof(Line), File))
                Rest = Line;
            fclose(File);
        }
        while (!Rest.empty() && (Rest.back() == '\n' || Rest.back() == '\r'))
            Rest.pop_back();
        while (!Rest.empty())
        {
            const size_t Comma = Rest.find(',');
            const std::string Item = Rest.substr(0, Comma);
            Rest = Comma == std::string::npos ? "" : Rest.substr(Comma + 1);
            const size_t At = Item.find('@');
            const size_t Dash = Item.find('-', At);
            if (At != std::string::npos && Dash != std::string::npos)
                Out.push_back({Item.substr(0, At), atof(Item.c_str() + At + 1), atof(Item.c_str() + Dash + 1)});
        }
        return Out;
    }();
    return Items;
}

void Press(port::PadState* State, const std::string& Name)
{
    static const char* const Analog[] = {"a", "b", "x", "y", "black", "white", "lt", "rt"};
    for (int i = 0; i < 8; i++)
    {
        if (Name == Analog[i])
            State->Analog[i] = 255;
    }
    if (Name == "start") State->Digital |= port::PAD_Start;
    if (Name == "back") State->Digital |= port::PAD_Back;
    if (Name == "up") State->Digital |= port::PAD_DpadUp;
    if (Name == "down") State->Digital |= port::PAD_DpadDown;
    if (Name == "left") State->Digital |= port::PAD_DpadLeft;
    if (Name == "right") State->Digital |= port::PAD_DpadRight;
    if (Name == "lx+") State->LeftX = 32767;
    if (Name == "lx-") State->LeftX = -32768;
    if (Name == "ly+") State->LeftY = 32767;
    if (Name == "ly-") State->LeftY = -32768;
    if (Name == "rx+") State->RightX = 32767;
    if (Name == "rx-") State->RightX = -32768;
    if (Name == "ry+") State->RightY = 32767;
    if (Name == "ry-") State->RightY = -32768;
}

// the rear touch pad's active area, read once at start
SceTouchPanelInfo GRearPanel;

// the xbox buttons the vita lacks, one per quarter of the rear touch pad
void ReadRearTouch(port::PadState* State)
{
    SceTouchData Touch;
    if (sceTouchPeek(SCE_TOUCH_PORT_BACK, &Touch, 1) < 0)
        return;
    const int MidX = (GRearPanel.minAaX + GRearPanel.maxAaX) / 2;
    const int MidY = (GRearPanel.minAaY + GRearPanel.maxAaY) / 2;
    for (SceUInt32 i = 0; i < Touch.reportNum; i++)
    {
        const bool Left = Touch.report[i].x < MidX;
        const bool Top = Touch.report[i].y < MidY;
        if (Top && Left)
            State->Analog[port::PAD_White] = 255;
        else if (Top)
            State->Analog[port::PAD_Black] = 255;
        else if (Left)
            State->Digital |= port::PAD_LeftThumb;
        else
            State->Digital |= port::PAD_RightThumb;
    }
}

int16_t StickValue(unsigned char Value, bool Flip)
{
    const int Centred = Flip ? 128 - Value : Value - 128;
    return static_cast<int16_t>(Centred < 0 ? Centred * 256 : Centred * 32767 / 127);
}

}

int port::RunApp(int (*game)(int, char**), int argc, char** argv)
{
    // the app manager's own options are not the game's. the game's command line comes from cmdline.txt beside the
    // game's folders, one argument per word, so a map can be picked without a rebuild.
    GGame = game;
    GArgs.push_back(argc > 0 && argv[0] ? argv[0] : "deltasquad");
    GArgs.push_back(std::string("BASEDIR=") + GameRoot + "System/");
    // the game starts in its System folder and writes its settings there; with only the iso copied it is not there yet
    sceIoMkdir("ux0:data/deltasquad", 0777);
    sceIoMkdir("ux0:data/deltasquad/System", 0777);
    if (FILE* File = fopen((std::string(GameRoot) + "cmdline.txt").c_str(), "rb"))
    {
        char Word[512];
        while (fscanf(File, "%511s", Word) == 1)
            GArgs.push_back(Word);
        fclose(File);
    }

    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_START);
    sceTouchGetPanelInfo(SCE_TOUCH_PORT_BACK, &GRearPanel);

    // the highest clocks a game may set
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);

    pthread_attr_t Attr;
    pthread_attr_init(&Attr);
    pthread_attr_setstacksize(&Attr, 16 * 1024 * 1024);
    pthread_t Thread;
    if (pthread_create(&Thread, &Attr, GameThread, nullptr) != 0)
    {
        sceClibPrintf("could not start the game thread\n");
        return 1;
    }
    pthread_join(Thread, nullptr);
    return 0;
}

void port::ReadPad(int index, PadState* state)
{
    memset(state, 0, sizeof(*state));
    SceCtrlData Data;
    if (index != 0 || sceCtrlPeekBufferPositive(0, &Data, 1) < 0)
        return;
    const auto Analog = [&](unsigned Button, int Slot)
    {
        state->Analog[Slot] = (Data.buttons & Button) ? 255 : 0;
    };
    Analog(SCE_CTRL_CROSS, PAD_A);
    Analog(SCE_CTRL_CIRCLE, PAD_B);
    Analog(SCE_CTRL_SQUARE, PAD_X);
    Analog(SCE_CTRL_TRIANGLE, PAD_Y);
    Analog(SCE_CTRL_LTRIGGER, PAD_LeftTrigger);
    Analog(SCE_CTRL_RTRIGGER, PAD_RightTrigger);
    if (Data.buttons & SCE_CTRL_UP) state->Digital |= PAD_DpadUp;
    if (Data.buttons & SCE_CTRL_DOWN) state->Digital |= PAD_DpadDown;
    if (Data.buttons & SCE_CTRL_LEFT) state->Digital |= PAD_DpadLeft;
    if (Data.buttons & SCE_CTRL_RIGHT) state->Digital |= PAD_DpadRight;
    if (Data.buttons & SCE_CTRL_START) state->Digital |= PAD_Start;
    if (Data.buttons & SCE_CTRL_SELECT) state->Digital |= PAD_Back;
    // the vita's sticks run from 0 at the top left to 255; the xbox's y grows upwards
    state->LeftX = StickValue(Data.lx, false);
    state->LeftY = StickValue(Data.ly, true);
    state->RightX = StickValue(Data.rx, false);
    state->RightY = StickValue(Data.ry, true);
    // headlamp top left, switch grenade top right, crouch bottom left, zoom bottom right
    ReadRearTouch(state);
    const double Now = sceKernelGetProcessTimeWide() / 1000000.0;
    for (const FSeqItem& Item : PadSequence())
    {
        if (Now >= Item.Start && Now < Item.End)
            Press(state, Item.Name);
    }
}

bool port::PadConnected(int index)
{
    return index == 0;
}

void port::ReadMouse(MouseState* state)
{
    memset(state, 0, sizeof(*state));
}

bool port::QuitRequested()
{
    return false;
}

const char* port::IniName()
{
    return "VitaPort.ini";
}

const char* port::SettingsName()
{
    return "VitaSettings.ini";
}

// the screen's own size
void port::DefaultResolution(int& width, int& height)
{
    width = 960;
    height = 544;
}

const char* port::ButtonIconFolder()
{
    return "Vita";
}

void port::PinWorkerThread()
{
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_0 | SCE_KERNEL_CPU_MASK_USER_1);
}

const char* port::ConsoleName()
{
    return "VITA";
}

const char* port::ButtonKeyName(int key)
{
    // the xbox's triggers are l and r, back is select; black and white are the rear pad's upper quarters and the
    // stick clicks its lower ones
    static const char* const Names[] = {"CROSS", "CIRCLE", "SQUARE", "TRIANGLE", "REAR TOP RIGHT", "REAR TOP LEFT",
        "L", "R", "UP", "DOWN", "LEFT", "RIGHT", "START", "SELECT", "L3", "R3"};
    return key >= 200 && key <= 215 ? Names[key - 200] : nullptr;
}
