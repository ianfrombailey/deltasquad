#include "EngineClasses.h"
#include "UnEngineGlobals.h"

#define CPP_PROPERTY(Name) static_cast<INT>(reinterpret_cast<BYTE*>(&this->Name) - reinterpret_cast<BYTE*>(static_cast<UObject*>(this)))

// 0x00477ac8. the time since the last input tick, set by UViewport::ReadInput.
DOUBLE GInputDeltaTime = 0.0;

// 0x000af150. the level time is passed in; nothing passes while a level loads.
static void UpdateInputDeltaTime(DOUBLE Time)
{
    static DOUBLE LastTime = -1.0; // 0x004311c8
    if (LastTime >= 0.0)
    {
        GInputDeltaTime = Time - LastTime;
        if (GIsLoadingLevel || GInputDeltaTime < 0.0)
            GInputDeltaTime = 0.0;
    }
    else
    {
        GInputDeltaTime = 0.0;
    }
    LastTime = Time;
}

void UViewport::ReadInput(FLOAT DeltaSeconds)
{
    if (DeltaSeconds != -1.f)
    {
        UpdateInput(0, DeltaSeconds);
        UpdateInputDeltaTime(GUnknown462110);
    }
    Input->ReadInput(DeltaSeconds, *GLog);
}

INT UInput::FKeyTimer::Update(INT State, FLOAT InDelta, FLOAT HoldDelay, FLOAT DoubleTapTime)
{
    if (State == 8)
        return 8;
    INT Result = 0;
    if (Hold == 0.f)
    {
        if (State == 1)
        {
            Hold = HoldDelay > 0.f ? HoldDelay : -1.f;
            Result = 1;
        }
    }
    else if (Hold > 0.f)
    {
        if (State == 0)
        {
            Hold = static_cast<FLOAT>(Hold - GInputDeltaTime);
            Result = Hold < 0.f ? 3 : 2;
        }
        else if (State == 5)
        {
            // let go before the hold delay: a tap, or a double tap inside the tap time
            Hold = 0.f;
            if (Tap > 0.f)
            {
                Result = 7;
                Tap = 0.f;
            }
            else
            {
                Result = 6;
                Tap = DoubleTapTime;
            }
        }
    }
    else
    {
        if (State == 0)
        {
            Result = 2;
        }
        else if (State == 5)
        {
            Result = 5;
            Hold = 0.f;
        }
    }
    Tap = static_cast<FLOAT>(Tap - GInputDeltaTime);
    return Result;
}

INT UInput::FKeyTimer::GetState() const
{
    if (Hold == 0.f)
        return 0;
    if (Hold < 0.f)
        return 1;
    return 3;
}

UInput::FInputReplay::~FInputReplay()
{
    if (Ar)
        delete Ar;
    Ar = NULL;
}

// 0x0045a798. where replays are written.
static FString GReplayDir(TEXT("Z:\\Out\\"));

BYTE UInput::FInputReplay::Start(const TCHAR* Name, BYTE bRecord, const TCHAR* InMapName, FOutputDevice& InAr)
{
    if (Ar)
    {
        if (bRecording)
        {
            InAr.Logf(TEXT("Already recording: %s"), *Filename);
            return 0;
        }
        InAr.Logf(TEXT("Already replaying: %s"), *Filename);
        return 0;
    }
    Filename = (GReplayDir * Name) + TEXT(".rep");
    Ar = bRecord ? GFileManager->CreateFileWriter(*Filename, 0, GLogDetail) : GFileManager->CreateFileReader(*Filename, 0, GLogDetail);
    if (!Ar)
    {
        InAr.Logf(TEXT("Cannot %s file %s"), bRecord ? TEXT("create") : TEXT("open"), *Filename);
        return 0;
    }

    bRecording = bRecord;
    bHasEvent = 0;
    Frame = 0;
    // the header: an id, a version and the map
    INT Id = 0;
    INT Version = 0;
    FString Map;
    if (bRecord)
    {
        Id = 0x55524550;
        Version = 0x62b4c;
        Map = InMapName;
    }
    Ar->Serialize(&Id, 4);
    Ar->Serialize(&Version, 4);
    if (Id != 0x55524550 || Version != 0x62b4c)
    {
        GWarn->Logf(NAME_Error, TEXT("Invalid replay file: ID = %X, Version = %d"), Id, Version);
        Stop();
        return 0;
    }
    *Ar << Map;
    if (Ar && !bRecording)
    {
        MapName = Map;
        if (Ar->IsLoading())
            NextType = 0;
        Ar->Serialize(&NextType, 1);
    }
    appRandInit(1);
    appSRandInit(1);
    return 1;
}

UBOOL UInput::FInputReplay::Stop()
{
    if (Ar)
        delete Ar;
    Ar = NULL;
    NextType = 0;
    bPaused = 0;
    bHasEvent = 0;
    return 1;
}

UBOOL UInput::FInputReplay::Sync(FLOAT& DeltaSeconds)
{
    if (Ar)
    {
        if (bRecording)
        {
            NextType = 10;
            INT Random = appRand();
            if (Ar->IsLoading())
                NextType = 0;
            Ar->Serialize(&NextType, 1);
            Ar->Serialize(&DeltaSeconds, 4);
            Ar->Serialize(&Random, 2);
            Ar->Flush();
        }
        else
        {
            if (NextType != 10)
            {
                GLog->Logf(NAME_Error, TEXT("Replay sync error, frame %d"), Frame);
                Stop();
                return 0;
            }
            const SWORD Random = static_cast<SWORD>(appRand());
            SWORD Recorded;
            Ar->Serialize(&DeltaSeconds, 4);
            Ar->Serialize(&Recorded, 2);
            if (Unknown18 > 0)
                Unknown18--;
            if (Ar->IsLoading())
                NextType = 0;
            Ar->Serialize(&NextType, 1);
            if (NextType == 11)
            {
                FString Skipped;
                *Ar << Skipped;
                if (Ar->IsLoading())
                    NextType = 0;
                Ar->Serialize(&NextType, 1);
            }
            if (Recorded != Random && Frame > 0)
            {
                GLog->Logf(NAME_Error, TEXT("Replay random-number inconsistency, frame %d"), Frame);
                Frame = -Frame;
            }
        }
    }
    Frame += Frame < 0 ? -1 : 1;
    return 1;
}

UBOOL UInput::FInputReplay::ReadEvent(INT* Event, UBOOL bAll)
{
    if (!Ar)
        return 0;
    if (bRecording)
    {
        // writes the event
        if (Ar->IsLoading())
            Event[0] = 0;
        Ar->Serialize(&Event[0], 1);
        if (Ar->IsLoading())
            Event[1] = 0;
        Ar->Serialize(&Event[1], 1);
        if (Event[0] == 8 || Event[0] == 9)
            Ar->Serialize(&Event[2], 4);
        return 1;
    }
    if (Ar->AtEnd())
    {
        Stop();
        return 0;
    }
    if (NextType == 0 || NextType == 10 || (!bAll && NextType == 9))
    {
        bHasEvent = 0;
        return 0;
    }
    Event[0] = NextType;
    if (Ar->IsLoading())
        Event[1] = 0;
    Ar->Serialize(&Event[1], 1);
    if (Event[0] == 8 || Event[0] == 9)
        Ar->Serialize(&Event[2], 4);
    else
        Event[2] = 0;
    if (Ar->IsLoading())
        NextType = 0;
    Ar->Serialize(&NextType, 1);
    bHasEvent = 1;
    return 1;
}

UInput::UInput()
{
    InputKeys = static_cast<UEnum*>(StaticFindObjectChecked(UEnum::StaticClass(), ANY_PACKAGE, TEXT("EInputKey")));
}

void UInput::Serialize(FArchive& Ar)
{
    Super::Serialize(Ar);
    Ar << InputKeys;
}

void UInput::StaticInitInput()
{
    FArchive ArDummy;

    // the alias struct
    UStruct* AliasStruct = new(StaticClass(), TEXT("Alias")) UStruct(nullptr);
    AliasStruct->PropertiesSize = sizeof(FAlias);
    // port: the members need 8-byte alignment on 64-bit targets
    AliasStruct->MinAlignment = alignof(FAlias);
    new(AliasStruct, TEXT("Alias"), RF_Public) UNameProperty(static_cast<INT>(offsetof(FAlias, Alias)), TEXT(""), CPF_Config);
    new(AliasStruct, TEXT("Command"), RF_Public) UStrProperty(static_cast<INT>(offsetof(FAlias, Command)), TEXT(""), CPF_Config);
    AliasStruct->Link(ArDummy, 0);

    // the alias list and a binding per key, named without the IK_
    UInput* Default = nullptr;
    UStructProperty* AliasesProperty = new(StaticClass(), TEXT("Aliases"), RF_Public)
        UStructProperty(static_cast<INT>(reinterpret_cast<BYTE*>(&Default->Aliases) - reinterpret_cast<BYTE*>(static_cast<UObject*>(Default))),
            TEXT("Aliases"), CPF_Config, AliasStruct);
    AliasesProperty->ArrayDim = ARRAY_COUNT(Default->Aliases);
    UEnum* Keys = static_cast<UEnum*>(StaticFindObjectChecked(UEnum::StaticClass(), ANY_PACKAGE, TEXT("EInputKey")));
    for (INT i = 1; i < ARRAY_COUNT(Default->Bindings); i++)
    {
        if (Keys->Names[i] != NAME_None)
        {
            const INT Offset = static_cast<INT>(reinterpret_cast<BYTE*>(&Default->Bindings[i]) - reinterpret_cast<BYTE*>(static_cast<UObject*>(Default)));
            new(StaticClass(), FName(*Keys->Names[i] + 3, FNAME_Add), RF_Public) UStrProperty(Offset, TEXT("RawKeys"), CPF_Config);
        }
    }
    StaticClass()->Link(ArDummy, 0);
    StaticClass()->GetDefaultObject()->LoadConfig(1);
}

UInput::FInputProperties* UInput::GetInputProperties(UClass* Class, FMemCache::FCacheItem*& Item)
{
    const QWORD CacheId = static_cast<QWORD>(Class ? Class->GetIndex() : 0) * 256 + 0x1f;
    FInputProperties* Result = reinterpret_cast<FInputProperties*>(GCache.Get(CacheId, Item, 16));
    if (!Result)
    {
        INT Count = 0;
        for (TFieldIterator<UProperty> It(Class); It; ++It)
        {
            if (It->PropertyFlags & CPF_Input)
                Count++;
        }
        Result = reinterpret_cast<FInputProperties*>(GCache.Create(CacheId, Item,
            static_cast<INT>(offsetof(FInputProperties, Properties) + Count * sizeof(UProperty*)), 16));
        Result->Num = Count;
        UProperty** Out = Result->Properties;
        for (TFieldIterator<UProperty> It(Class); It; ++It)
        {
            if (It->PropertyFlags & CPF_Input)
                *Out++ = *It;
        }
    }
    return Result;
}

void UInput::Init(UViewport* InViewport)
{
    Viewport = InViewport;
    ResetInput();
    GLog->Logf(NAME_Init, TEXT("Input system initialized for %s"), Viewport->GetName());
}

UBOOL UInput::Process(FOutputDevice& Ar, INT iKey, INT State, FLOAT InDelta, BYTE bExec)
{
    UPlayerInput* PlayerInput = Viewport->Actor->PlayerInput;
    const INT NewState = KeyTimers[iKey].Update(State, InDelta, PlayerInput->ButtonHoldDelay, PlayerInput->DoubleTapThreshold);
    if (!bExec || !NewState || !Bindings[iKey].Len())
        return 0;

    Unknown38 = 0.0;
    Action = NewState;
    Delta = InDelta;
    ExecInputCommands(*Bindings[iKey], Ar);
    // a tap or double tap also releases, and a long hold also holds
    if (NewState == 6 || NewState == 7 || NewState == 3)
    {
        Action = NewState == 3 ? 2 : 5;
        Unknown38 = 0.0;
        Delta = InDelta;
        ExecInputCommands(*Bindings[iKey], Ar);
    }
    Action = 0;
    Unknown38 = 0.0;
    Delta = 0.f;
    return 1;
}

void UInput::DirectAxis(INT iKey, FLOAT Length, FLOAT InDelta)
{
    Process(*GLog, iKey, 8, Length, 1);
}

void UInput::ReadInput(FLOAT DeltaSeconds, FOutputDevice& Ar)
{
    if (!GIsRunning)
        return;
    FMemCache::FCacheItem* Item = nullptr;
    FInputProperties* Properties = GetInputProperties(Viewport->Actor->GetClass(), Item);
    if (DeltaSeconds > 0.f)
    {
        for (INT i = 0; i < 255; i++)
            Process(*GLog, i, 0, DeltaSeconds, 1);
        // played back input
        if (Replay.Ar && !Replay.bRecording)
        {
            INT Event[3];
            while (Replay.ReadEvent(Event, 0))
                GEngine->InputEvent(Viewport, Event[1], Event[0], *reinterpret_cast<FLOAT*>(&Event[2]));
        }
    }
    else
    {
        for (INT i = 0; i < Properties->Num; i++)
        {
            if (Cast<UFloatProperty>(Properties->Properties[i]))
                *reinterpret_cast<FLOAT*>(reinterpret_cast<BYTE*>(Viewport->Actor) + Properties->Properties[i]->Offset) = 0.f;
        }
    }
    Item->Unlock();
}

void UInput::ResetInput()
{
    for (INT i = 0; i < ARRAY_COUNT(KeyTimers); i++)
        KeyTimers[i] = FKeyTimer();
    for (TFieldIterator<UByteProperty> It(Viewport->Actor->GetClass()); It; ++It)
    {
        if (It->PropertyFlags & CPF_Input)
            *(reinterpret_cast<BYTE*>(Viewport->Actor) + It->Offset) = 0;
    }
    for (TFieldIterator<UFloatProperty> It(Viewport->Actor->GetClass()); It; ++It)
    {
        if (It->PropertyFlags & CPF_Input)
            *reinterpret_cast<FLOAT*>(reinterpret_cast<BYTE*>(Viewport->Actor) + It->Offset) = 0.f;
    }
    Unknown38 = 0.0;
    Action = 0;
    Delta = 0.f;
    Viewport->UpdateInput(1, 0.f);
}

const TCHAR* UInput::GetKeyName(INT Key) const
{
    if (Key >= 0 && Key < 255 && appStrlen(*InputKeys->Names[Key]) > 3)
        return *InputKeys->Names[Key] + 3;
    return TEXT("");
}

const TCHAR* UInput::GetLocalizedKeyName(INT Key)
{
    if (Key < 0 || Key >= 255)
        return TEXT("");
    TCHAR* Result = appStaticString1024();
    appStrncpy(Result, Viewport->GetLocalizedKeyName(static_cast<BYTE>(Key)), 1024);
    if (!appStrcmp(Result, TEXT("UNKNOWN")))
        appStrncpy(Result, GetKeyName(Key), 1024);
    return appStrupr(Result);
}

UBOOL UInput::FindKeyName(const TCHAR* KeyName, INT& iKey) const
{
    TCHAR Temp[256];
    appSprintf(Temp, TEXT("IK_%s"), KeyName);
    FName Name(Temp, FNAME_Find);
    if (Name == NAME_None)
        return 0;
    return InputKeys->Names.FindItem(Name, iKey);
}

BYTE* UInput::FindButtonName(UObject* Object, const TCHAR* ButtonName) const
{
    FName Button(ButtonName, FNAME_Find);
    if (Button == NAME_None)
        return nullptr;
    FMemCache::FCacheItem* Item;
    FInputProperties* Properties = GetInputProperties(Object->GetClass(), Item);
    INT i;
    for (i = 0; i < Properties->Num; i++)
    {
        if (Properties->Properties[i]->GetFName() == Button && Cast<UByteProperty>(Properties->Properties[i]))
            break;
    }
    Item->Unlock();
    if (i < Properties->Num)
        return reinterpret_cast<BYTE*>(Object) + Properties->Properties[i]->Offset;
    return nullptr;
}

FLOAT* UInput::FindAxisName(UObject* Object, const TCHAR* ButtonName) const
{
    FName Axis(ButtonName, FNAME_Find);
    if (Axis == NAME_None)
        return nullptr;
    FMemCache::FCacheItem* Item;
    FInputProperties* Properties = GetInputProperties(Object->GetClass(), Item);
    INT i;
    for (i = 0; i < Properties->Num; i++)
    {
        if (Properties->Properties[i]->GetFName() == Axis && Cast<UFloatProperty>(Properties->Properties[i]))
            break;
    }
    Item->Unlock();
    if (i < Properties->Num)
        return reinterpret_cast<FLOAT*>(reinterpret_cast<BYTE*>(Object) + Properties->Properties[i]->Offset);
    return nullptr;
}

void UInput::ExecInputCommands(const TCHAR* Cmd, FOutputDevice& Ar)
{
    TCHAR Line[256];
    while (ParseLine(&Cmd, Line, ARRAY_COUNT(Line)))
    {
        const TCHAR* Str = Line;
        // OnDown and OnUp only run while the named key is down or up, and end the binding
        INT KeyState;
        if (ParseCommand(&Str, TEXT("OnDown")))
            KeyState = 1;
        else
            KeyState = ParseCommand(&Str, TEXT("OnUp")) ? 0 : -1;
        if (KeyState >= 0)
        {
            FString KeyName;
            INT Key;
            if (!ParseToken(Str, KeyName, 0) || !FindKeyName(*KeyName, Key) || KeyDown(Key) != KeyState)
                continue;
        }

        UBOOL bViewport;
        UBOOL bRun = 1;
        if (ParseCommand(&Str, TEXT("OnRelease")))
            bViewport = bRun = Action == 5;
        else if (ParseCommand(&Str, TEXT("OnPressHold")))
            bViewport = bRun = Action == 3;
        else if (ParseCommand(&Str, TEXT("OnTap")))
            bViewport = bRun = Action == 6;
        else if (ParseCommand(&Str, TEXT("OnDoubleTap")))
            bViewport = bRun = Action == 7;
        else
            bViewport = Action == 1;
        if (bRun)
        {
            if (bViewport)
                Viewport->Exec(Str, Ar);
            else
                Exec(Str, Ar);
        }
        if (KeyState >= 0)
            return;
    }
}

UBOOL UInput::Exec(const TCHAR* Str, FOutputDevice& Ar)
{
    TCHAR Temp[256];
    static UBOOL InAlias = 0; // 0x00477bbc

    APlayerController* Player = Viewport->Actor;
    if (ParseCommand(&Str, TEXT("BUTTON")))
    {
        // the controller's button, or its pawn's
        if (Player && ParseToken(Str, Temp, ARRAY_COUNT(Temp), 0))
        {
            BYTE* Button = FindButtonName(Player, Temp);
            if (!Button && Player->Pawn)
                Button = FindButtonName(Player->Pawn, Temp);
            if (Button)
            {
                if (Action == 1)
                    *Button = 1;
                else if (Action == 5 && *Button)
                    *Button = 0;
                return 1;
            }
        }
        Ar.Log(TEXT("Bad Button command"));
        return 1;
    }
    if (ParseCommand(&Str, TEXT("PULSE")))
    {
        if (Player && ParseToken(Str, Temp, ARRAY_COUNT(Temp), 0))
        {
            BYTE* Button = FindButtonName(Player, Temp);
            if (!Button && Player->Pawn)
                Button = FindButtonName(Player->Pawn, Temp);
            if (Button)
            {
                if (Action == 1)
                    *Button = 1;
                return 1;
            }
        }
        Ar.Log(TEXT("Bad Button command"));
        return 1;
    }
    if (ParseCommand(&Str, TEXT("TOGGLE")))
    {
        BYTE* Button;
        if (Player && ParseToken(Str, Temp, ARRAY_COUNT(Temp), 0) && (Button = FindButtonName(Player, Temp)) != nullptr)
        {
            if (Action == 1)
                *Button ^= 0x80;
            return 1;
        }
        Ar.Log(TEXT("Bad Toggle command"));
        return 1;
    }
    if (ParseCommand(&Str, TEXT("AXIS")))
    {
        FLOAT* Axis;
        if (Player && ParseToken(Str, Temp, ARRAY_COUNT(Temp), 0) && (Axis = FindAxisName(Player, Temp)) != nullptr)
        {
            FLOAT Speed = 1.f;
            if (!Parse(Str, TEXT("SPEEDBASE="), Speed))
                Parse(Str, TEXT("SPEED="), Speed);
            if (Action == 8)
                Speed *= Delta;
            else if (Action != 2)
                return 1;
            *Axis += Speed;
            return 1;
        }
        Ar.Logf(TEXT("%s Bad Axis command"), Str);
        return 1;
    }
    if (ParseCommand(&Str, TEXT("COUNT")))
    {
        BYTE* Count;
        if (Player && ParseToken(Str, Temp, ARRAY_COUNT(Temp), 0) && (Count = FindButtonName(Player, Temp)) != nullptr)
        {
            (*Count)++;
            return 1;
        }
        Ar.Logf(TEXT("%s Bad Count command"), Str);
        return 1;
    }
    if (ParseCommand(&Str, TEXT("KEYNAME")))
    {
        Ar.Log(GetKeyName(appAtoi(Str)));
        return 1;
    }
    if (ParseCommand(&Str, TEXT("LOCALIZEDKEYNAME")))
    {
        Ar.Log(GetLocalizedKeyName(appAtoi(Str)));
        return 1;
    }
    if (ParseCommand(&Str, TEXT("KEYBINDING")))
    {
        INT Key;
        if (FindKeyName(Str, Key) && Bindings[Key].Len())
            Ar.Log(*Bindings[Key]);
        return 1;
    }
    if (ParseCommand(&Str, TEXT("BINDKEY")))
    {
        FString KeyName;
        INT Key;
        if (ParseToken(Str, KeyName, 0) && FindKeyName(*KeyName, Key))
            Bindings[Key] = Str;
        return 1;
    }

    // an alias runs its command as a binding
    if (!InAlias && ParseToken(Str, Temp, ARRAY_COUNT(Temp), 0))
    {
        FName Name(Temp, FNAME_Find);
        if (Name != NAME_None)
        {
            for (INT i = 0; i < ARRAY_COUNT(Aliases); i++)
            {
                if (Aliases[i].Alias == Name)
                {
                    InAlias = 1;
                    ExecInputCommands(*Aliases[i].Command, Ar);
                    InAlias = 0;
                    return 1;
                }
            }
        }
    }
    return 0;
}

BYTE UInput::KeyDown(INT i)
{
    return KeyTimers[Clamp(i, 0, 254)].GetState() != 0;
}

INT UInput::FindKeyForBinding(const TCHAR* Command)
{
    for (INT i = 0; i < 255; i++)
    {
        if (!appStricmp(*Bindings[i], Command))
            return i;
    }
    return 0;
}

UBOOL UInput::FindKeysForBinding(const TCHAR* Command, TArray<INT>& Keys)
{
    UBOOL Found = 0;
    for (INT i = 0; i < 255; i++)
    {
        if (!appStricmp(*Bindings[i], Command))
        {
            Keys.AddItem(i);
            Found = 1;
        }
    }
    return Found;
}

UBOOL UViewport::Lock(BYTE* HitData, INT* HitSize)
{
    LockTime = GUnknown462110;
    FrameCount++;
    bHitTesting = HitData != nullptr;
    RI = RenDev->Lock(this, HitData, HitSize);
    Unknown188 = (Actor && Actor->RendMap == 8) ? 16 : 1;
    return RI != nullptr;
}

void UViewport::Unlock()
{
    RenDev->Unlock(RI);
}

void UViewport::Present()
{
    RenDev->Present(this);
    Unknown7C = 0;
    LastUpdateTime = LockTime;
}
