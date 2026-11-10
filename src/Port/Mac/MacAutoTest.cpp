// dev aid: DELTASQUAD_AUTOTEST=<seconds per level> plays the running map with cheats and logs "AT:" lines.
// it runs weapon and squad commands, tours the path network, completes scripted waits and kills enemies.
#include "EngineClasses.h"
#include "UnEngineGlobals.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

bool GMetalDumpRequest = false;

namespace
{

template <typename T>
T* FieldPtr(UObject* Object, const TCHAR* Name)
{
    UProperty* Property = FindField<UProperty>(Object->GetClass(), Name);
    return Property ? reinterpret_cast<T*>(reinterpret_cast<BYTE*>(Object) + Property->Offset) : nullptr;
}

bool IsA(UObject* Object, const char* ClassName)
{
    for (UClass* Class = Object->GetClass(); Class; Class = Class->GetSuperClass())
    {
        if (!strcmp(Class->GetName(), ClassName))
            return true;
    }
    return false;
}

struct FAutoTest
{
    double LevelSeconds = 0.0;
    ULevel* Level = nullptr;
    std::string LevelName;
    double LevelStart = 0.0, NextStep = 0.0, NextSolve = 0.0, NextKill = 0.0, NextHealth = 0.0;
    bool bCheats = false, bFinished = false;
    INT Team = 0;
    INT Travels = 0;
    size_t Command = 0, Tour = 0, Marker = 0;
    bool bHolding = false;
    std::vector<FVector> Stops;
    std::vector<AActor*> Markers;
    std::map<std::string, double> EventTimes;
    std::set<std::string> Reported;

    void Exec(UViewport* Viewport, const std::string& Command_)
    {
        GLog->Logf(TEXT("AT: exec %s"), Command_.c_str());
        Viewport->Exec(Command_.c_str(), *GLog);
    }

    void Report(const std::string& Line)
    {
        if (Reported.insert(Line).second)
            GLog->Logf(TEXT("AT: %s"), Line.c_str());
    }

    void Teleport(UViewport* Viewport, const FVector& Where)
    {
        char Text[128];
        snprintf(Text, sizeof(Text), "SetCoords %f %f %f", Where.X, Where.Y, Where.Z + 90.f);
        Exec(Viewport, Text);
    }

    void BeginLevel(ULevel* NewLevel)
    {
        const std::string Previous = LevelName;
        Level = NewLevel;
        LevelName = Level->GetOuter()->GetName();
        if (!Previous.empty())
        {
            GLog->Logf(TEXT("AT: travel %s -> %s"), Previous.c_str(), LevelName.c_str());
            Travels++;
        }
        GLog->Logf(TEXT("AT: level %s"), LevelName.c_str());
        LevelStart = appSeconds();
        NextStep = NextSolve = NextKill = NextHealth = 0.0;
        bCheats = bHolding = false;
        Command = Tour = Marker = ModeStep = 0;
        Stops.clear();
        Markers.clear();
        EventTimes.clear();
        Reported.clear();
    }

    void Collect()
    {
        std::vector<FVector> Paths;
        for (INT i = 0; i < Level->Actors.Num(); i++)
        {
            AActor* Actor = Level->Actors[i];
            if (!Actor)
                continue;
            if (IsA(Actor, "NavigationPoint"))
                Paths.push_back(Actor->Location);
            else if (!strncmp(Actor->GetClass()->GetName(), "Marker", 6) || IsA(Actor, "UseTrigger") || !strcmp(Actor->GetClass()->GetName(), "Trigger"))
                Markers.push_back(Actor);
        }
        const size_t Step = Paths.size() > 40 ? Paths.size() / 40 : 1;
        for (size_t i = 0; i < Paths.size(); i += Step)
            Stops.push_back(Paths[i]);
        if (Markers.size() > 25)
        {
            std::vector<AActor*> Some;
            for (size_t i = 0; i < Markers.size(); i += Markers.size() / 25 + 1)
                Some.push_back(Markers[i]);
            Markers = Some;
        }
        GLog->Logf(TEXT("AT: paths %d stops %d markers %d"), (INT)Paths.size(), (INT)Stops.size(), (INT)Markers.size());
    }

    UViewport* Viewport_ = nullptr;

    void CheckPawns()
    {
        INT Pawns = 0, Enemies = 0, Frozen = 0;
        for (INT i = 0; i < Level->Actors.Num(); i++)
        {
            AActor* Actor = Level->Actors[i];
            if (!Actor || Actor->bDeleteMe || !IsA(Actor, "Pawn"))
                continue;
            Pawns++;
            const FVector& L = Actor->Location;
            if (std::isnan(L.X) || std::isnan(L.Y) || std::isnan(L.Z))
                Report(std::string("nan location ") + Actor->GetName());
            const BYTE* Team = FieldPtr<BYTE>(Actor, TEXT("TeamIndex"));
            if (Team && (*Team == 4 || *Team == 5 || *Team == 8))
                Enemies++;
            if (Actor->Mesh && !Actor->IsAnimating(0) && !Actor->bHidden)
            {
                Frozen++;
                Report(std::string("not animating ") + Actor->GetClass()->GetName());
            }
        }
        APawn* Player = Viewport_ && Viewport_->Actor ? Viewport_->Actor->Pawn : nullptr;
        GLog->Logf(TEXT("AT: pawns %d enemies %d frozen %d t=%.0f at %.0f,%.0f,%.0f"), Pawns, Enemies, Frozen, appSeconds() - LevelStart, Player ? Player->Location.X : 0.f, Player ? Player->Location.Y : 0.f, Player ? Player->Location.Z : 0.f);
    }

    void KillEnemies(APawn* Player)
    {
        static UClass* Damage = Cast<UClass>(UObject::StaticFindObject(UClass::StaticClass(), ANY_PACKAGE, TEXT("DamageType"), 0));
        for (INT i = 0; i < Level->Actors.Num(); i++)
        {
            AActor* Actor = Level->Actors[i];
            if (!Actor || Actor->bDeleteMe || Actor == Player || !IsA(Actor, "Pawn"))
                continue;
            const BYTE* Team = FieldPtr<BYTE>(Actor, TEXT("TeamIndex"));
            if (Team && (*Team == 4 || *Team == 5 || *Team == 8))
                Actor->eventTakeDamage(1000000.f, Player, Actor->Location, FVector(0, 0, 0), Damage, NAME_None);
        }
    }

    // steps every scripted controller that waits on something the player would do
    void Solve(UViewport* Viewport, APawn* Player)
    {
        const double Now = appSeconds();
        std::string Waiting;
        for (INT i = 0; i < Level->Actors.Num(); i++)
        {
            AActor* Actor = Level->Actors[i];
            if (!Actor || Actor->bDeleteMe || !IsA(Actor, "ScriptedController"))
                continue;
            UObject** CurrentPtr = FieldPtr<UObject*>(Actor, TEXT("CurrentAction"));
            UObject* Action = CurrentPtr ? *CurrentPtr : nullptr;
            if (!Action)
                continue;
            const char* ClassName = Action->GetClass()->GetName();
            Waiting += ClassName;
            Waiting += " ";
            if (!strcmp(ClassName, "ACTION_WaitForEvent"))
            {
                FName* Event = FieldPtr<FName>(Action, TEXT("ExternalEvent"));
                const std::string Name = **Event;
                double& Last = EventTimes[Name];
                if (Now - Last > 25.0)
                {
                    Last = Now;
                    Exec(Viewport, std::string("Trig ") + Name);
                }
            }
            else if (!strcmp(ClassName, "ACTION_WaitForPlayer"))
            {
                AController* Controller = static_cast<AController*>(Actor);
                const FVector Target = Controller->Pawn ? Controller->Pawn->Location : Actor->Location;
                double& Last = EventTimes[std::string("player ") + Actor->GetName()];
                if (Now - Last > 15.0)
                {
                    Last = Now;
                    Teleport(Viewport, Target);
                }
            }
        }
        LastWaiting = Waiting;
    }


    // logs the state a save has to bring back
    void LogState(const char* Label, APlayerController* PC)
    {
        APawn* Pawn = PC->Pawn;
        INT Actors = 0, Weapons = 0, Pawns = 0;
        for (INT i = 0; i < Level->Actors.Num(); i++)
        {
            AActor* Actor = Level->Actors[i];
            if (!Actor || Actor->bDeleteMe)
                continue;
            Actors++;
            Weapons += IsA(Actor, "Inventory") && Actor->Owner == Pawn;
            Pawns += IsA(Actor, "Pawn");
        }
        FLOAT* Health = Pawn ? FieldPtr<FLOAT>(Pawn, TEXT("Health")) : nullptr;
        GLog->Logf(TEXT("AT: state %s map=%s pos=%.0f,%.0f,%.0f health=%.0f items=%d pawns=%d actors=%d pcstate=%s time=%.1f"), Label, LevelName.c_str(),
                   Pawn ? Pawn->Location.X : 0.f, Pawn ? Pawn->Location.Y : 0.f, Pawn ? Pawn->Location.Z : 0.f, Health ? *Health : -1.f, Weapons, Pawns, Actors,
                   PC->GetStateFrame() && PC->GetStateFrame()->StateNode ? PC->GetStateFrame()->StateNode->GetName() : "none", PC->Level->TimeSeconds);
    }


    // lists script data the warnings point at: missing condition actors and empty action slots
    void DumpScripts()
    {
        std::set<std::string> Conditions;
        for (INT i = 0; i < Level->Actors.Num(); i++)
        {
            AActor* Actor = Level->Actors[i];
            if (Actor && IsA(Actor, "TriggeredCondition"))
                Conditions.insert(*Actor->Tag);
        }
        for (INT Index = 0; Index < Level->Actors.Num(); Index++)
        {
            AActor* It = Level->Actors[Index];
            if (!It)
                continue;
            TArray<UObject*>* Actions = FieldPtr<TArray<UObject*>>(It, TEXT("Actions"));
            if (!Actions)
                continue;
            std::string Line;
            bool bNull = false;
            for (INT i = 0; i < Actions->Num(); i++)
            {
                UObject* Action = (*Actions)[i];
                bNull |= !Action;
                Line += Action ? Action->GetClass()->GetName() + 7 : "NULL";
                Line += " ";
                if (Action && !strcmp(Action->GetClass()->GetName(), "ACTION_IfCondition"))
                {
                    FName* Tag = FieldPtr<FName>(Action, TEXT("TriggeredConditionTag"));
                    GLog->Logf(TEXT("AT: ifcondition %s tag=%s found=%d"), It->GetName(), **Tag, (INT)Conditions.count(**Tag));
                }
            }
            if (bNull)
                GLog->Logf(TEXT("AT: nullaction %s: %s"), It->GetName(), Line.c_str());
        }
    }


    // equips each carried weapon, fires it at a summoned droid and logs ammo, projectiles and damage
    std::vector<std::string> WeaponNames;
    size_t WeaponIndex = 0;
    int WeaponPhase = 0;
    bool bGrenade = false;
    AActor* Dummy = nullptr;

    AActor* FindNewest(const char* ClassName)
    {
        for (INT i = Level->Actors.Num() - 1; i >= 0; i--)
        {
            AActor* Actor = Level->Actors[i];
            if (Actor && !Actor->bDeleteMe && !strcmp(Actor->GetClass()->GetName(), ClassName))
                return Actor;
        }
        return nullptr;
    }

    void LogWeapon(const char* Label, APawn* Pawn)
    {
        AWeapon* Weapon = Pawn->Weapon;
        AActor* Ammo = Weapon ? *FieldPtr<AActor*>(Weapon, TEXT("AmmoType")) : nullptr;
        INT* Count = Ammo ? FieldPtr<INT>(Ammo, TEXT("AmmoAmount")) : nullptr;
        INT Projectiles = 0;
        for (INT i = 0; i < Level->Actors.Num(); i++)
            Projectiles += Level->Actors[i] && !Level->Actors[i]->bDeleteMe && IsA(Level->Actors[i], "Projectile");
        FLOAT* Health = Dummy && !Dummy->bDeleteMe ? FieldPtr<FLOAT>(Dummy, TEXT("Health")) : nullptr;
        GLog->Logf(TEXT("AT: weapon %s %s anim=%d ammo=%d proj=%d target=%.0f"), Label, Weapon ? Weapon->GetClass()->GetName() : "none", Weapon ? (INT)Weapon->IsAnimating(0) : -1,
                   Count ? *Count : -1, Projectiles, Health ? *Health : -1.f);
    }

    void RunWeapons(UEngine* Engine, UViewport* Viewport, APawn* Pawn, double Now)
    {
        if (Now < NextStep)
            return;
        NextStep = Now + 1.5;
        if (WeaponNames.empty())
        {
            for (AActor* Item = Pawn->Inventory; Item; Item = Item->Inventory)
            {
                if (IsA(Item, "Weapon"))
                    WeaponNames.push_back(std::string(Item->GetClass()->GetOuter()->GetName()) + "." + Item->GetClass()->GetName());
            }
            GLog->Logf(TEXT("AT: weapons %d"), (INT)WeaponNames.size());
        }
        if (WeaponIndex >= WeaponNames.size())
        {
            GLog->Logf(TEXT("AT: weapons done"));
            Engine->Exec(TEXT("EXIT"), *GLog);
            NextStep = Now + 1000.0;
            return;
        }
        switch (WeaponPhase++)
        {
        case 0:
            bGrenade = false;
            for (AActor* Item = Pawn->Inventory; Item; Item = Item->Inventory)
            {
                BYTE* Type = FieldPtr<BYTE>(Item, TEXT("WeaponType"));
                if (Type && *Type == 3 && WeaponNames[WeaponIndex].find(Item->GetClass()->GetName()) != std::string::npos)
                {
                    bGrenade = true;
                    *FieldPtr<AActor*>(Pawn, TEXT("CurrentGrenade")) = Item;
                }
            }
            if (!bGrenade)
                Exec(Viewport, "GetWeapon " + WeaponNames[WeaponIndex]);
            break;
        case 1:
        {
            static UClass* DroidClass = UObject::StaticLoadClass(AActor::StaticClass(), nullptr, TEXT("CTCharacters.BattleDroid"), nullptr, 0, nullptr);
            const FVector Dir = Viewport->Actor->Rotation.Vector();
            Dummy = Level->SpawnActor(DroidClass, NAME_None, Pawn->Location + FVector(Dir.X, Dir.Y, 0.f) * 250.f, FRotator(0, 0, 0));
            GLog->Logf(TEXT("AT: target %s"), Dummy ? Dummy->GetName() : "none");
            break;
        }
        case 2: LogWeapon(bGrenade ? "grenade" : "start", Pawn); Exec(Viewport, bGrenade ? "ThrowGrenade" : "Fire"); break;
        case 3: LogWeapon("firing", Pawn); break;
        case 4: Exec(Viewport, "StopFire"); LogWeapon("fired", Pawn); Exec(Viewport, "AltFire"); break;
        case 5: Exec(Viewport, "StopFire"); LogWeapon("alt", Pawn); Exec(Viewport, "ForceReload"); break;
        case 6:
            LogWeapon("reload", Pawn);
            if (Dummy && !Dummy->bDeleteMe)
                Viewport->Actor->XLevel->DestroyActor(Dummy);
            Dummy = nullptr;
            WeaponPhase = 0;
            WeaponIndex++;
            break;
        }
    }


    void LogSquad(const char* Label, APawn* Player)
    {
        std::string Line;
        for (INT i = 0; i < Level->Actors.Num(); i++)
        {
            AActor* Actor = Level->Actors[i];
            if (!Actor || Actor->bDeleteMe || Actor == Player || !IsA(Actor, "Pawn") || static_cast<APawn*>(Actor)->Squad != Player->Squad)
                continue;
            char Text[320];
            AController* Controller = static_cast<APawn*>(Actor)->Controller;
            const FStateFrame* Frame = Controller ? Controller->GetStateFrame() : nullptr;
            snprintf(Text, sizeof(Text), "%s:%.0f,%s,%s,v%.0f ", Actor->GetClass()->GetName(), (Actor->Location - Player->Location).Size(), Controller ? Controller->GetClass()->GetName() : "none",
                     Frame && Frame->StateNode ? Frame->StateNode->GetName() : "-", Actor->Velocity.Size());
            Line += Text;
        }
        GLog->Logf(TEXT("AT: squad %s %s"), Label, Line.c_str());
    }

    size_t ModeStep = 0;
    int MenuPhase = 0;

    // scripted checks with fixed times. returns true while a mode owns the tick.
    bool RunMode(const std::string& Mode, UEngine* Engine, UViewport* Viewport, APlayerController* PC, double Age)
    {
        struct FStep { double At; const char* Command; };
        static const FStep Save[] = {
            {25, "=state before"}, {26, "#SaveGame attest"}, {33, "=state saved"}, {34, "$teleport"}, {38, "=state moved"},
            {40, "LoadGame attest"}, {62, "=state loaded"}, {80, "=state later"}, {82, "@"}};
        static const FStep Incap[] = {
            {20, "=state alive"}, {21, "!damage"}, {25, "=state hit1"}, {35, "=state wait1"}, {60, "=state wait2"}, {62, "Revive"},
            {66, "=state revived"}, {68, "!damage"}, {72, "=state hit2"}, {110, "=state wait3"}, {112, "@"}};
        const FStep* Steps = Mode == "save" ? Save : Incap;
        const size_t Count = Mode == "save" ? sizeof(Save) / sizeof(Save[0]) : sizeof(Incap) / sizeof(Incap[0]);
        while (ModeStep < Count && Age >= Steps[ModeStep].At)
        {
            const char* Command_ = Steps[ModeStep++].Command;
            if (Command_[0] == '=')
                LogState(Command_ + 7, PC);
            else if (Command_[0] == '#')
                Engine->Exec(Command_ + 1, *GLog);
            else if (Command_[0] == '$')
            {
                if (!Stops.empty())
                    Teleport(Viewport, Stops[Stops.size() / 2]);
            }
            else if (Command_[0] == '@')
                Engine->Exec(TEXT("EXIT"), *GLog);
            else if (Command_[0] == '!')
            {
                if (PC->Pawn)
                {
                    static UClass* Damage = Cast<UClass>(UObject::StaticFindObject(UClass::StaticClass(), ANY_PACKAGE, TEXT("DamageType"), 0));
                    PC->Pawn->eventTakeDamage(100000.f, nullptr, PC->Pawn->Location, FVector(0, 0, 0), Damage, NAME_None);
                }
            }
            else
                Exec(Viewport, Command_);
        }
        return true;
    }

    // opens each menu class in turn over the running level
    bool RunMenus(UViewport* Viewport, double Now)
    {
        static std::vector<std::string> Names = [] {
            std::vector<std::string> Out;
            const char* Text = getenv("DELTASQUAD_AUTOTEST_MENUS");
            std::string Rest = Text ? Text : "";
            while (!Rest.empty())
            {
                const size_t Comma = Rest.find(',');
                Out.push_back(Rest.substr(0, Comma));
                Rest = Comma == std::string::npos ? "" : Rest.substr(Comma + 1);
            }
            return Out;
        }();
        if (Now < NextStep)
            return true;
        NextStep = Now + 1.0;
        if (ModeStep >= Names.size())
        {
            GLog->Logf(TEXT("AT: menus done"));
            GEngine->Exec(TEXT("EXIT"), *GLog);
            NextStep = Now + 1000.0;
            return true;
        }
        if (MenuPhase == 0)
            
        {
            struct { FString Menu; UBOOL bDisconnect; FString Msg1; FString Msg2; } Parms;
            Parms.Menu = FString(Names[ModeStep].c_str());
            Parms.bDisconnect = 0;
            static FName NAME_ClientOpenMenu(TEXT("ClientOpenMenu"), FNAME_Intrinsic);
            Viewport->Actor->ProcessEvent(Viewport->Actor->FindFunctionChecked(NAME_ClientOpenMenu), &Parms);
        }
        else if (MenuPhase == 2)
            GMetalDumpRequest = true;
        else if (MenuPhase == 3)
        {
            UObject* Console = Viewport->Console;
            if (Console)
                Console->ProcessEvent(Console->FindFunctionChecked(FName(TEXT("KeyMenuClose"), FNAME_Intrinsic)), nullptr);
            ModeStep++;
        }
        MenuPhase = (MenuPhase + 1) % 4;
        return true;
    }

    std::string LastWaiting;

    void Tick(UEngine* Engine, UViewport* Viewport)
    {
        Viewport_ = Viewport;
        ULevel* Current = static_cast<UGameEngine*>(Engine)->GLevel;
        if (!Current)
            return;
        const std::string CurrentName = Current->GetOuter()->GetName();
        if (Current != Level || CurrentName != LevelName)
            BeginLevel(Current);
        APlayerController* PC = Viewport->Actor;
        const double Now = appSeconds();
        const double Age = Now - LevelStart;
        if (PC && !PC->Pawn && Age >= 12.0 && Now >= NextStep)
        {
            // multiplayer starts as a waiting player, and a dead one restarts the same way
            NextStep = Now + 3.0;
            const FStateFrame* Frame = PC->GetStateFrame();
            const char* State = Frame && Frame->StateNode ? Frame->StateNode->GetName() : "none";
            Report(std::string("waiting in ") + State);
            if (!strcmp(State, "ChooseTeam") || (Team++ % 2) == 0)
                Exec(Viewport, "ChangeTeam 0");
            Exec(Viewport, "Fire");
        }
        if (!PC || !PC->Pawn)
            return;
        if (Age < 12.0)
            return;
        if (!bCheats)
        {
            bCheats = true;
            PC->ProcessEvent(PC->FindFunctionChecked(FName(TEXT("AddCheats"), FNAME_Intrinsic)), nullptr);
            if (!getenv("DELTASQUAD_AUTOTEST_MORTAL"))
                Exec(Viewport, "TheMatulaakLives");
            Exec(Viewport, "AllWeapons");
            Exec(Viewport, "Loaded");
            Collect();
        }
        static const std::string Mode = getenv("DELTASQUAD_AUTOTEST_MODE") ? getenv("DELTASQUAD_AUTOTEST_MODE") : "";
        if (Mode == "dump")
        {
            if (!ModeStep++)
            {
                DumpScripts();
                Engine->Exec(TEXT("EXIT"), *GLog);
            }
            return;
        }
        if (Mode == "menu")
        {
            RunMenus(Viewport, Now);
            return;
        }
        if (Mode == "squad")
        {
            static const struct { double At; const char* What; } Script[] = {
                {20, "=start"}, {60, "=t60"}, {80, "=scripted"}, {100, "=t100"}, {81, "$"}, {82, "SquadRecall"}, {90, "=near8"}, {115, "=near33"}, {116, "SetStanceHold"},
                {117, "$"}, {135, "=hold"}, {136, "SetStanceOffensive"}, {137, "SquadRecall"}, {165, "=follow"}, {167, "@"}};
            while (ModeStep < sizeof(Script) / sizeof(Script[0]) && Age >= Script[ModeStep].At)
            {
                const char* What = Script[ModeStep++].What;
                if (What[0] == '=')
                    LogSquad(What + 1, PC->Pawn);
                else if (What[0] == '$' && getenv("DELTASQUAD_AUTOTEST_NOTP"))
                    continue;
                else if (What[0] == '$')
                {
                    // the path node closest to 1200 units away
                    AActor* Best = nullptr;
                    FLOAT BestError = 1e10f;
                    for (INT i = 0; i < Level->Actors.Num(); i++)
                    {
                        AActor* Actor = Level->Actors[i];
                        if (!Actor || !IsA(Actor, "NavigationPoint"))
                            continue;
                        const FLOAT Error = fabsf((Actor->Location - PC->Pawn->Location).Size() - 1200.f);
                        if (Error < BestError)
                        {
                            BestError = Error;
                            Best = Actor;
                        }
                    }
                    if (Best)
                        Teleport(Viewport, Best->Location);
                }
                else if (What[0] == '@')
                    Engine->Exec(TEXT("EXIT"), *GLog);
                else
                    Exec(Viewport, What);
            }
            return;
        }
        if (Mode == "movie")
        {
            if (Age >= 14.0 && !ModeStep++)
                Exec(Viewport, std::string("PlayMovie 0 1 0 0 ") + getenv("DELTASQUAD_AUTOTEST_MENUS"));
            if (Age >= LevelSeconds)
                Engine->Exec(TEXT("EXIT"), *GLog);
            return;
        }
        if (Mode == "weapons")
        {
            RunWeapons(Engine, Viewport, PC->Pawn, Now);
            return;
        }
        if (Mode == "skip")
        {
            if (Now >= NextHealth)
            {
                NextHealth = Now + 5.0;
                CheckPawns();
            }
            if (Age >= LevelSeconds && !ModeStep++)
                Exec(Viewport, "Darman");
            if (ModeStep && Age >= LevelSeconds + 20.0)
            {
                GLog->Logf(TEXT("AT: skip failed %s"), LevelName.c_str());
                Engine->Exec(TEXT("EXIT"), *GLog);
            }
            return;
        }
        if (Mode == "pad")
        {
            if (Now >= NextHealth)
            {
                NextHealth = Now + 1.0;
                APawn* Pawn = PC->Pawn;
                AWeapon* Weapon = Pawn->Weapon;
                AActor* Ammo = Weapon ? *FieldPtr<AActor*>(Weapon, TEXT("AmmoType")) : nullptr;
                INT* Count = Ammo ? FieldPtr<INT>(Ammo, TEXT("AmmoAmount")) : nullptr;
                GLog->Logf(TEXT("AT: pad t=%.0f pos=%.0f,%.0f,%.0f yaw=%d weapon=%s ammo=%d phys=%d crouch=%d state=%s"), Age, Pawn->Location.X, Pawn->Location.Y, Pawn->Location.Z,
                           PC->Rotation.Yaw & 0xffff, Weapon ? Weapon->GetClass()->GetName() : "none", Count ? *Count : -1, (INT)Pawn->Physics, (INT)Pawn->bIsCrouched,
                           PC->GetStateFrame() && PC->GetStateFrame()->StateNode ? PC->GetStateFrame()->StateNode->GetName() : "none");
            }
            return;
        }
        if (!Mode.empty())
        {
            RunMode(Mode, Engine, Viewport, PC, Age);
            return;
        }
        if (Now >= NextHealth)
        {
            NextHealth = Now + 6.0;
            CheckPawns();
        }
        static const char* const MaxTravels = getenv("DELTASQUAD_AUTOTEST_TRAVELS");
        if (Age >= LevelSeconds || (MaxTravels && Travels >= atoi(MaxTravels) && Age >= 40.0))
        {
            if (!bFinished)
            {
                bFinished = true;
                GLog->Logf(TEXT("AT: timeout %s waiting %s"), LevelName.c_str(), LastWaiting.c_str());
                Engine->Exec(TEXT("EXIT"), *GLog);
            }
            return;
        }
        static const char* const Commands[] = {
            "SwitchWeapon 1", "Fire", "StopFire", "AltFire", "ForceReload", "SwitchWeapon 2", "Fire", "StopFire", "AltFire",
            "SwitchWeapon 3", "Fire", "StopFire", "ForceReload", "SwitchWeapon 4", "Fire", "StopFire", "AltFire",
            "SwitchWeapon 5", "Fire", "StopFire", "ThrowGrenade", "NextWeapon", "Fire", "StopFire", "PrevWeapon",
            "ToggleHeadlamp", "GotoVisionMode 2", "GotoVisionMode 1", "GotoVisionMode 0", "ToggleHeadlamp",
            "SquadEngage", "SquadRecall", "SetStanceHold", "SetStanceDefensive", "SetStanceOffensive", "ToggleCautious",
            "CancelAllOrders", "CancelAllMarkers", "Jump", "ShowWeaponState", "ListInventory"};
        const size_t CommandCount = sizeof(Commands) / sizeof(Commands[0]);
        if (Now >= NextStep)
        {
            NextStep = Now + (Command < CommandCount ? 1.2 : 1.8);
            if (Command < CommandCount)
                Exec(Viewport, Commands[Command++]);
            else if (Tour < Stops.size())
                Teleport(Viewport, Stops[Tour++]);
            else if (Marker < Markers.size())
            {
                if (bHolding)
                {
                    Exec(Viewport, "StopUse");
                    bHolding = false;
                    Marker++;
                }
                else
                {
                    AActor* Target = Markers[Marker];
                    bool bAlive = false;
                    for (INT i = 0; i < Level->Actors.Num() && !bAlive; i++)
                        bAlive = Level->Actors[i] == Target;
                    if (!bAlive || Target->bDeleteMe)
                        Marker++;
                    else
                    {
                        Teleport(Viewport, Target->Location);
                        Exec(Viewport, "Use");
                        bHolding = true;
                        NextStep = Now + 7.0;
                    }
                }
            }
        }
        if (Now >= NextKill && Command >= CommandCount)
        {
            NextKill = Now + 12.0;
            KillEnemies(PC->Pawn);
        }
        if (Now >= NextSolve && Tour >= Stops.size())
        {
            NextSolve = Now + 1.5;
            Solve(Viewport, PC->Pawn);
        }
    }
};

}

void RunAutoTest(UEngine* Engine, UViewport* Viewport)
{
    static const char* Text = getenv("DELTASQUAD_AUTOTEST");
    if (!Text || !Viewport)
        return;
    static FAutoTest Test = [] {
        FAutoTest Out;
        Out.LevelSeconds = atof(Text);
        return Out;
    }();
    Test.Tick(Engine, Viewport);
}
