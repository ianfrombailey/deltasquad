#pragma once

#include "Core.h"
#include "UnMath.h"

class UEngine;
class UCubemapManager;
class UAudioSubsystem;
class UGlobalTempObjects;

// a value of the second map in FStatGraph; its fields are not known yet
struct FStatGraphUnknown5C
{
    INT Unknown0;
    INT Unknown4;
    INT Unknown8;
};

// graphs of named stats drawn over the game view
class FStatGraph
{
public:
    // 0x00198f0a
    FStatGraph()
        : Unknown0(1), Unknown4(0), Unknown28(250.f), Unknown2C(150.f), Unknown30(100.f), Unknown34(200.f)
        , Unknown38(100), Unknown3C(0), Unknown40(0.33f), Unknown44(100), Unknown50(0)
    {}

    // 0x00199041
    void Reset()
    {
        Unknown18.Empty();
        Unknown8.Empty();
    }

    // 0x00199134. GRAPH and BARGRAPH.
    UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar);

    // set hides the line graph
    INT                                  Unknown0;
    INT                                  Unknown4;
    TMap<FString, INT>                   Unknown8;
    TArray<INT>                          Unknown18;
    TArray<INT>                          Unknown20;
    FLOAT                                Unknown28;
    FLOAT                                Unknown2C;
    FLOAT                                Unknown30;
    FLOAT                                Unknown34;
    INT                                  Unknown38;
    INT                                  Unknown3C;
    FLOAT                                Unknown40;
    BYTE                                 Unknown44;
    TArray<INT>                          Unknown48;
    // set shows the bar graph
    INT                                  Unknown50;
    TArray<INT>                          Unknown54;
    TMap<FString, FStatGraphUnknown5C>   Unknown5C;
    TArray<INT>                          Unknown6C;
};

// debug lines and boxes drawn for one frame
class FTempLineBatcher
{
public:
    // 0x000a3f6b
    FTempLineBatcher() = default;

    // 0x0008929b. CT's name.
    void AddLine(const FVector& Start, const FVector& End, FColor Color)
    {
        LineStart.AddItem(Start);
        LineEnd.AddItem(End);
        LineColor.AddItem(Color);
    }

    // 0x00089339. CT's name.
    void AddBox(const FBox& Box, FColor Color)
    {
        BoxArray.AddItem(Box);
        BoxColor.AddItem(Color);
    }

    // 0x0015d603. draws everything and forgets all but the staying lines.
    void Render(class FRenderInterface* RI, UBOOL bZTest);
    UBOOL HasLines() const { return LineStart.Num() + Unknown28.Num() + BoxArray.Num() > 0; }

    TArray<FVector> LineStart;
    TArray<FVector> LineEnd;
    TArray<FColor>  LineColor;
    TArray<FBox>    BoxArray;
    TArray<FColor>  BoxColor;
    // likely the lines AddStayingLine keeps between frames
    TArray<FVector> Unknown28;
    TArray<FVector> Unknown30;
    TArray<FColor>  Unknown38;
};

// a memory budget and what has been counted against it
struct FMemBudget
{
    INT Budget;
    INT Unknown4;
    INT Unknown8;
    INT UnknownC;
};

// the memory budgets inside FEngineStats; its real name is not known
struct FEngineMemStats
{
    // 0x00168b27. splits the xbox's 64 MB between the budgets.
    void InitMemBudgets();
    // 0x00168a57
    void UpdateMemTotals();

    INT        TotalMemory;
    INT        Unknown4[9];
    FMemBudget Unknown28;
    FMemBudget Unknown38[13];
    FMemBudget Unknown108;
    FMemBudget Unknown118[8];
    INT        Unknown198;
    FMemBudget Unknown19C;
    INT        Unknown1AC;
    INT        Unknown1B0;
};

// memory and frame stats for the on-screen display
class FEngineStats
{
public:
    // 0x00169cb3
    void Init() { Unknown1598.InitMemBudgets(); }

    // shown stats, toggled by STAT MEM, MAIN, FPS, PAWNS, HIGH and NET
    BYTE            Unknown0;
    BYTE            Unknown1;
    BYTE            Unknown2;
    BYTE            Unknown3;
    BYTE            Unknown4;
    BYTE            Unknown5;
    // toggled by TVSAFEZONE
    BYTE            Unknown6;
    // the stat records the constructor (0x0016936e) builds from +0x8 are not added yet
    FEngineMemStats Unknown1598;
};

// an element of FRenderUnknown's first array; its fields are not known yet
struct FRenderUnknownEntry
{
    INT    Unknown0;
    INT    Unknown4;
    INT    Unknown8;
    DOUBLE UnknownC;
    INT    Unknown14;
};

// a render-side cache with 64 slots, reset whenever the level or its detail mode changes. its class and its
// virtual functions are not known yet; the xbox gives it a vtable at 0x003dcbac.
class FRenderUnknown
{
public:
    // 0x00136bce
    void Reset()
    {
        Unknown704 = 0.0;
        Unknown710 = 0;
        Unknown714 = 0;
        Unknown70C = 0.f;
        memset(Unknown4, 0, sizeof(Unknown4));
        memset(Unknown604, 0, sizeof(Unknown604));
    }

    FRenderUnknownEntry Unknown4[64];
    INT                 Unknown604[64];
    DOUBLE              Unknown704;
    FLOAT               Unknown70C;
    INT                 Unknown710;
    INT                 Unknown714;
};

// 0x004a9508
// 0x004a9508
extern FEngineStats        GEngineStats;
// 0x004aacb0
extern FRenderUnknown      GRenderUnknown;
// 0x00462100
extern FMemStack           GEngineMem;
// 0x00462120
extern FMemCache           GCache;
// 0x00462118
extern UEngine*            GEngine;
// 0x0046211c
extern UCubemapManager*    GCubemapManager;
// 0x00462110. name invented. the level time at the last level tick.
extern FLOAT               GUnknown462110;
// 0x00461950. name invented. set by the xbox audio subsystem; null on the server.
extern UAudioSubsystem*    GAudioSubsystem;
// 0x004ab448, 0x004ab44c, 0x004ab450. names invented. the iMUSE music glue's state: whether the music was
// started, the level it plays for, and the player's pawn. only the xbox audio subsystem starts it.
extern UBOOL               GIMuseStarted;
extern ALevelInfo*         GIMuseLevelInfo;
extern APawn*              GIMusePlayerPawn;
// 0x004ab4b4
extern FStatGraph*         GStatGraph;
// 0x0049f8c8
extern FTempLineBatcher*   GTempLineBatcher;
// 0x00477700
extern UGlobalTempObjects* GGlobalTempObjects;
// 0x0045a768. set while LoadMap runs.
extern UBOOL               GIsLoadingLevel;
// 0x0045a724. CT's name; nothing sets it on the server.
extern UBOOL               GUseFrontEnd;

// pc names. answers a cd key challenge; the launcher registers one.
class ICDKeyResponder
{
public:
    virtual void GetResponse(const ANSICHAR* Challenge, const ANSICHAR* CDKey, ANSICHAR* Response) = 0;
};

class CDKeyResponseInterface
{
public:
    static ICDKeyResponder* mpCDKeyInterface; // 0x00472294
    static FString CDKey;                     // 0x00472298, empty on the xbox
    static FString GetCDKey() { return CDKey; }
};

// 0x0007d454
FString GetCDKeyResponse(const TCHAR* Challenge);
// 0x0007d441
FString GetCDKeyHash();
