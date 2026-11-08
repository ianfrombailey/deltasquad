#include "XInterfaceClasses.h"
#include "UnEngineGlobals.h"
#include <cctype>
#include <cstring>

// 0x00243170
static void ConsoleManageMenuBackgroundMusic(UConsole* Console, AMenu* M)
{
    static FName NAME_ManageMenuBackgroundMusic(TEXT("ManageMenuBackgroundMusic"), FNAME_Intrinsic);
    struct { AMenu* M; } Parms{M};
    Console->ProcessEvent(Console->FindFunctionChecked(NAME_ManageMenuBackgroundMusic), &Parms);
}

// the console of the owning player, when the owner is a player controller that has one
static UConsole* OwnerConsole(AActor* Owner)
{
    APlayerController* PC = Cast<APlayerController>(Owner);
    if (PC && PC->Player && PC->Player->Console)
        return PC->Player->Console;
    return NULL;
}

// carries the input state of the old menu over to a menu that is taking over
static void HandOverInput(AMenuBase* Old, AMenuBase* New)
{
    if (Old->LastInputSource == 1)
    {
        New->bDeferAutoFocus = 0;
        New->MouseX = Old->MouseX;
        New->MouseY = Old->MouseY;
    }
    else
    {
        New->bDeferAutoFocus = 1;
        New->bDeferAutoFocusMouseMove = 1;
        New->MouseX = 0.f;
        New->MouseY = 0.f;
    }
    New->CrossFadeDir = 2;
    New->CrossFadeLevel = 0.f;
}

void AMenuBase::CloseMenu()
{
    GLog->Logf(TEXT("CloseMenu()"));
    TravelMenu = NULL;
    CrossFadeDir = 1;
    AMenuBase* Next = NULL;
    AMenuBase* Underlay = Cast<AMenuBase>(UnderlayMenu);
    if (Underlay)
    {
        Next = Underlay;
        Next->ModulateDir = 2;
        if (LastInputSource == 1)
        {
            Next->bDeferAutoFocus = 0;
            Next->MouseX = MouseX;
            Next->MouseY = MouseY;
        }
        else
        {
            Next->bDeferAutoFocus = 1;
            Next->bDeferAutoFocusMouseMove = 0;
        }
        Next->eventTransferTransientElements(this);
    }
    else if (AMenuBase* Previous = Cast<AMenuBase>(PreviousMenu))
    {
        Next = Previous;
        Next->CrossFadeDir = 2;
        if (LastInputSource == 1)
        {
            Next->bDeferAutoFocus = 0;
            Next->MouseX = MouseX;
            Next->MouseY = MouseY;
        }
        else
        {
            Next->bDeferAutoFocus = 1;
            Next->bDeferAutoFocusMouseMove = 1;
        }
        Next->eventTransferTransientElements(this);
    }
    if (UConsole* Console = OwnerConsole(Owner))
        ConsoleManageMenuBackgroundMusic(Console, Next);
    if (!bPersistent)
        eventStopBackgroundMovie();
    MouseRepeatDelayCurrent = 0.f;
    PlaySound(SoundTweenOut, 1.f, 1.f);
}

void AMenuBase::OverlayMenu(AMenu* NewMenu, const FString& InArgs)
{
    if (!NewMenu)
        return;
    GLog->Logf(TEXT("OverlayMenu(%s)"), NewMenu->GetName());
    NewMenu->UnderlayMenu = this;
    TravelMenu = NewMenu;
    ModulateDir = 1;
    if (AMenuBase* New = Cast<AMenuBase>(NewMenu))
    {
        HandOverInput(this, New);
        New->eventTransferTransientElements(this);
        New->eventInit(InArgs);
    }
    if (!bPersistent)
        eventStopBackgroundMovie();
    MouseRepeatDelayCurrent = 0.f;
    PlaySound(SoundTweenIn, 1.f, 1.f);
    if (UConsole* Console = OwnerConsole(Owner))
        ConsoleManageMenuBackgroundMusic(Console, TravelMenu);
}

void AMenuBase::GotoMenu(AMenu* NewMenu, const FString& InArgs)
{
    if (!NewMenu)
        return;
    // the live passcode menu does not give way to the sign-in menu while an auto update is pending
    if (TravelMenu && !appStricmp(GetName(), TEXT("MenuLivePasscode"))
        && !appStricmp(TravelMenu->GetName(), TEXT("MenuLiveAutoUpdate"))
        && !appStricmp(NewMenu->GetName(), TEXT("MenuLiveSignIn")))
        return;
    GLog->Logf(TEXT("GotoMenu(%s)"), NewMenu->GetName());
    TravelMenu = NewMenu;
    NewMenu->PreviousMenu = PreviousMenu;
    if (AMenuBase* New = Cast<AMenuBase>(TravelMenu))
    {
        HandOverInput(this, New);
        New->eventTransferTransientElements(this);
        New->eventInit(InArgs);
    }
    if (!bPersistent)
        eventStopBackgroundMovie();
    CrossFadeDir = 1;
    MouseRepeatDelayCurrent = 0.f;
    PlaySound(SoundTweenIn, 1.f, 1.f);
    if (UConsole* Console = OwnerConsole(Owner))
        ConsoleManageMenuBackgroundMusic(Console, TravelMenu);
}

void AMenuBase::CallMenu(AMenu* NewMenu, const FString& InArgs)
{
    if (!NewMenu)
        return;
    GLog->Logf(TEXT("CallMenu(%s)"), NewMenu->GetName());
    TravelMenu = NewMenu;
    NewMenu->PreviousMenu = this;
    if (AMenuBase* New = Cast<AMenuBase>(TravelMenu))
    {
        HandOverInput(this, New);
        New->eventTransferTransientElements(this);
        New->eventInit(InArgs);
    }
    if (!bPersistent)
        eventStopBackgroundMovie();
    CrossFadeDir = 1;
    MouseRepeatDelayCurrent = 0.f;
    PlaySound(SoundTweenIn, 1.f, 1.f);
    if (UConsole* Console = OwnerConsole(Owner))
        ConsoleManageMenuBackgroundMusic(Console, TravelMenu);
}

void AMenuBase::PlaySound(USound* Sound, FLOAT Volume, FLOAT Pitch)
{
    if (!Sound)
        return;
    UClient* Client = XLevel->Engine->Client;
    // the xbox reads the duration and drops it
    if (Sound->GetDuration() != 0.f)
        Sound->GetDuration();
    if (!Client)
        return;
    for (INT i = 0; i < Client->Viewports.Num(); i++)
    {
        APlayerController* Actor = Client->Viewports[i]->Actor;
        if (Owner == Actor && Actor && Actor->ViewTarget && Actor->XLevel == XLevel)
            Actor->CheckHearSound(Actor->ViewTarget, Sound, 0);
    }
}

// 0x00239d73
void AMenuBase::execCloseMenu(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    CloseMenu();
}

// 0x00239da0
void AMenuBase::execOverlayMenu(FFrame& Stack, RESULT_DECL)
{
    P_GET_OBJECT(AMenu, InOverlayMenu);
    P_GET_STR(InArgs);
    P_FINISH;
    OverlayMenu(InOverlayMenu, InArgs);
}

// 0x00239e39
void AMenuBase::execGotoMenu(FFrame& Stack, RESULT_DECL)
{
    P_GET_OBJECT(AMenu, InTravelMenu);
    P_GET_STR(InArgs);
    P_FINISH;
    GotoMenu(InTravelMenu, InArgs);
}

// 0x00239ed2
void AMenuBase::execCallMenu(FFrame& Stack, RESULT_DECL)
{
    P_GET_OBJECT(AMenu, InTravelMenu);
    P_GET_STR(InArgs);
    P_FINISH;
    CallMenu(InTravelMenu, InArgs);
}

// 0x0023e276
void AMenuBase::execGetAppTime(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    *(FLOAT*)Result = appSeconds();
}

// 0x0023ffb2
void AMenuBase::execHandleInputBack(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (bAcceptInput)
        CloseMenu();
}


UBOOL AMenuBase::IsMenuClass(const UStructProperty* Prop, FName StructName)
{
    for (UStruct* Struct = Prop->Struct; Struct; Struct = Struct->SuperField)
        if (Struct->GetFName() == StructName)
            return 1;
    return 0;
}

UBOOL AMenuBase::IsMenuClass(const FMenuWidgetBase* Widget, FName StructName) const
{
    UStructProperty* Prop = FindStructProperty(Widget);
    return Prop ? IsMenuClass(Prop, StructName) : 0;
}

UStructProperty* AMenuBase::FindStructProperty(UStructProperty* Prop, void* Data, const FMenuWidgetBase* Widget)
{
    if (Data == Widget)
        return Prop;
    for (TFieldIterator<UProperty> It(Prop->Struct); It; ++It)
    {
        if (It->IsA(UStructProperty::StaticClass()))
        {
            UStructProperty* Sub = CastChecked<UStructProperty>(*It);
            for (INT i = 0; i < Sub->ArrayDim; i++)
            {
                UStructProperty* Found = FindStructProperty(Sub, (BYTE*)Data + Sub->Offset + i * Sub->GetElementSize(), Widget);
                if (Found)
                    return Found;
            }
        }
        else if (It->IsA(UArrayProperty::StaticClass()))
        {
            UArrayProperty* Array = CastChecked<UArrayProperty>(*It);
            if (!Array->Inner->IsA(UStructProperty::StaticClass()))
                continue;
            UStructProperty* Inner = CastChecked<UStructProperty>(Array->Inner);
            for (INT i = 0; i < Array->ArrayDim; i++)
            {
                FArray* Items = (FArray*)((BYTE*)Data + Array->Offset + i * Array->GetElementSize());
                for (INT j = 0; j < Items->Num(); j++)
                {
                    UStructProperty* Found = FindStructProperty(Inner, (BYTE*)Items->GetData() + j * Inner->GetElementSize(), Widget);
                    if (Found)
                        return Found;
                }
            }
        }
    }
    return NULL;
}

UStructProperty* AMenuBase::FindStructProperty(const FMenuWidgetBase* Widget) const
{
    for (TFieldIterator<UProperty> It(GetClass()); It; ++It)
    {
        UStructProperty* Prop = Cast<UStructProperty>(*It);
        if (!Prop)
            continue;
        for (INT i = 0; i < Prop->ArrayDim; i++)
        {
            UStructProperty* Found = FindStructProperty(Prop, (BYTE*)this + Prop->Offset + i * Prop->GetElementSize(), Widget);
            if (Found)
                return Found;
        }
    }
    GLog->Logf(NAME_Error, TEXT("Can't find foreign widgets!"));
    return NULL;
}

UBOOL AMenuBase::ContainsWidget(UStructProperty* Prop, void* Data, const FMenuWidgetBase* Widget)
{
    if (Data == Widget)
        return 1;
    for (TFieldIterator<UProperty> It(Prop->Struct); It; ++It)
    {
        if (It->IsA(UStructProperty::StaticClass()))
        {
            UStructProperty* Sub = CastChecked<UStructProperty>(*It);
            for (INT i = 0; i < Sub->ArrayDim; i++)
                if (ContainsWidget(Sub, (BYTE*)Data + Sub->Offset + i * Sub->GetElementSize(), Widget))
                    return 1;
        }
        else if (It->IsA(UArrayProperty::StaticClass()))
        {
            UArrayProperty* Array = CastChecked<UArrayProperty>(*It);
            if (!Array->Inner->IsA(UStructProperty::StaticClass()))
                continue;
            UStructProperty* Inner = CastChecked<UStructProperty>(Array->Inner);
            for (INT i = 0; i < Array->ArrayDim; i++)
            {
                FArray* Items = (FArray*)((BYTE*)Data + Array->Offset + i * Array->GetElementSize());
                for (INT j = 0; j < Items->Num(); j++)
                    if (ContainsWidget(Inner, (BYTE*)Items->GetData() + j * Inner->GetElementSize(), Widget))
                        return 1;
            }
        }
    }
    return 0;
}

FMenuWidgetBase* AMenuBase::FindContainingWidget(const FMenuWidgetBase* Widget) const
{
    for (TFieldIterator<UProperty> It(GetClass()); It; ++It)
    {
        if (It->Category == FName(NAME_MenuDefault))
            continue;
        UStructProperty* Prop = Cast<UStructProperty>(*It);
        if (!Prop)
            continue;
        for (INT i = 0; i < Prop->ArrayDim; i++)
        {
            BYTE* Data = (BYTE*)this + Prop->Offset + i * Prop->GetElementSize();
            if (ContainsWidget(Prop, Data, Widget))
                return (FMenuWidgetBase*)Data;
        }
    }
    GLog->Logf(NAME_Error, TEXT("Can't find foreign widgets!"));
    return NULL;
}

FMenuWidgetBase* AMenuBase::FindWidget(FName WidgetName) const
{
    for (TFieldIterator<UProperty> It(GetClass()); It; ++It)
    {
        if (It->GetFName() != WidgetName)
            continue;
        UStructProperty* Prop = Cast<UStructProperty>(*It);
        if (Prop && IsMenuClass(Prop, FName(NAME_MenuWidgetBase)))
            return (FMenuWidgetBase*)((BYTE*)this + Prop->Offset);
        GLog->Logf(NAME_Error, TEXT("FindStructProperty() -- %s is not a MenuWidgetBase!"), *WidgetName);
        return NULL;
    }
    GLog->Logf(NAME_Error, TEXT("FindStructProperty() find widget %s!"), *WidgetName);
    return NULL;
}

UProperty* AMenuBase::FindSubProp(UStructProperty* Prop, FName PropName)
{
    for (TFieldIterator<UProperty> It(Prop->Struct); It; ++It)
        if (It->GetFName() == PropName)
            return *It;
    return NULL;
}

UFunction* AMenuBase::FindCallback(FName Callback, FName EventName, FName PropName)
{
    if (Callback != NAME_None)
    {
        if (UFunction* Function = FindFunctionGlobal(Callback))
            return Function;
        GLog->Logf(NAME_Error, TEXT("Couldn't find menu callback event %s"), *Callback);
    }
    if (EventName != NAME_None && PropName != NAME_None)
    {
        FString Name = FString::Printf(TEXT("%s%s"), *PropName, *EventName);
        if (UFunction* Function = FindFunctionGlobal(FName(*Name, FNAME_Add)))
            return Function;
    }
    return NULL;
}

UBOOL AMenuBase::DispatchCallback(FName Callback, FName EventName, FName PropName, INT ContextID)
{
    UFunction* Function = FindCallback(Callback, EventName, PropName);
    if (Function)
        ProcessEvent(Function, &ContextID);
    return Function != NULL;
}

void AMenuBase::DeSelectCheckbox(FMenuCheckBox* CheckBox, FName PropName, const FMenuCheckBox* Selected)
{
    if (CheckBox != Selected && CheckBox->Group == Selected->Group && CheckBox->bSelected)
    {
        CheckBox->bSelected = 0;
        DispatchCallback(CheckBox->OnToggle, FName(TEXT("OnToggle"), FNAME_Add), PropName, CheckBox->ContextID);
    }
}

void AMenuBase::DeSelectCheckboxes(UStruct* Struct, BYTE* Data, FMenuCheckBox* Selected)
{
    for (TFieldIterator<UProperty> It(Struct); It; ++It)
    {
        if (It->Category == FName(NAME_MenuDefault))
            continue;
        UStructProperty* Prop = Cast<UStructProperty>(*It);
        if (!Prop)
            continue;
        if (IsMenuClass(Prop, FName(NAME_MenuCheckBox)))
        {
            for (INT i = 0; i < Prop->ArrayDim; i++)
                DeSelectCheckbox((FMenuCheckBox*)(Data + Prop->Offset + i * Prop->GetElementSize()), Prop->GetFName(), Selected);
        }
        else
        {
            for (INT i = 0; i < Prop->ArrayDim; i++)
                DeSelectCheckboxes(Prop->Struct, Data + Prop->Offset + i * Prop->GetElementSize(), Selected);
        }
    }
}

UBOOL AMenuBase::DispatchCallback(FName Callback, FName EventName, FName PropName, FName Parm)
{
    UFunction* Function = FindCallback(Callback, EventName, PropName);
    if (Function)
        ProcessEvent(Function, &Parm);
    return Function != NULL;
}

FString AMenuBase::RetrieveLocalizedKeyName(INT Key)
{
    return Cast<UGameEngine>(GEngine)->GetLocalizedKeyName((BYTE)Key);
}

// 0x00239f6b
void AMenuBase::execRetrieveLocalizedKeyName(FFrame& Stack, RESULT_DECL)
{
    P_GET_INT(Key);
    P_FINISH;
    *(FString*)Result = RetrieveLocalizedKeyName(Key);
}

void AMenuBase::SetMousePos(INT X, INT Y)
{
    APlayerController* PC = Cast<APlayerController>(Owner);
    if (!PC || !PC->Player)
        return;
    FStringOutputDevice Out;
    PC->Player->Exec(*FString::Printf(TEXT("SETMOUSE %d %d"), X, Y), Out);
    if (Out.Len())
        GLog->Logf(NAME_Error, TEXT("Couldn't set mouse: %s"), *Out);
    MouseX = (FLOAT)X;
    MouseY = (FLOAT)Y;
}

// 0x0023faa9. whether the two areas share any horizontal span.
static UBOOL OverlapsX(const FMenuActiveWidget* A, const FMenuActiveWidget* B)
{
    const FFloatBox& a = A->ActiveArea;
    const FFloatBox& b = B->ActiveArea;
    return (a.X1 >= b.X1 && b.X2 >= a.X1) || (a.X2 >= b.X1 && b.X2 >= a.X2)
        || (b.X1 >= a.X1 && a.X2 >= b.X1) || (b.X2 >= a.X1 && a.X2 >= b.X2);
}

// 0x0023fb07. whether the two areas share any vertical span.
static UBOOL OverlapsY(const FMenuActiveWidget* A, const FMenuActiveWidget* B)
{
    const FFloatBox& a = A->ActiveArea;
    const FFloatBox& b = B->ActiveArea;
    return (a.Y1 >= b.Y1 && b.Y2 >= a.Y1) || (a.Y2 >= b.Y1 && b.Y2 >= a.Y2)
        || (b.Y1 >= a.Y1 && a.Y2 >= b.Y1) || (b.Y2 >= a.Y1 && a.Y2 >= b.Y2);
}

// picks between Best and Candidate once both lie in the wanted direction: the one lined up with Current, else the nearer
static FMenuActiveWidget* PickCloser(FMenuActiveWidget* Current, FMenuActiveWidget* Best, FMenuActiveWidget* Candidate,
    UBOOL (*Overlaps)(const FMenuActiveWidget*, const FMenuActiveWidget*))
{
    UBOOL CandidateLined = Overlaps(Current, Candidate);
    UBOOL BestLined = Overlaps(Current, Best);
    if (CandidateLined && !BestLined)
        return Candidate;
    if (!CandidateLined && BestLined)
        return Best;
    const FRenderBounds& C = Current->ActiveArea;
    FLOAT CandidateY = C.PosY - Candidate->ActiveArea.PosY, CandidateX = C.PosX - Candidate->ActiveArea.PosX;
    FLOAT BestX = C.PosX - Best->ActiveArea.PosX, BestY = C.PosY - Best->ActiveArea.PosY;
    if (BestY * BestY + BestX * BestX > CandidateY * CandidateY + CandidateX * CandidateX)
        return Candidate;
    return Best;
}

// 0x0023fc0d
static FMenuActiveWidget* NextLeft(FMenuActiveWidget* Current, FMenuActiveWidget* Best, FMenuActiveWidget* Candidate)
{
    if (!(Candidate->ActiveArea.X1 < Current->ActiveArea.X1))
        return Best;
    if (0.01f > Abs(Candidate->ActiveArea.PosX - Current->ActiveArea.PosX))
        return Best;
    if (!(Best->ActiveArea.X1 < Current->ActiveArea.X1))
        return Candidate;
    return PickCloser(Current, Best, Candidate, OverlapsY);
}

// 0x0023fcd3
static FMenuActiveWidget* NextRight(FMenuActiveWidget* Current, FMenuActiveWidget* Best, FMenuActiveWidget* Candidate)
{
    if (!(Current->ActiveArea.X2 < Candidate->ActiveArea.X2))
        return Best;
    if (0.01f > Abs(Candidate->ActiveArea.PosX - Current->ActiveArea.PosX))
        return Best;
    if (!(Current->ActiveArea.X2 < Best->ActiveArea.X2))
        return Candidate;
    return PickCloser(Current, Best, Candidate, OverlapsY);
}

// 0x0023fd99
static FMenuActiveWidget* NextUp(FMenuActiveWidget* Current, FMenuActiveWidget* Best, FMenuActiveWidget* Candidate)
{
    if (!(Candidate->ActiveArea.Y1 < Current->ActiveArea.Y1))
        return Best;
    if (0.01f > Abs(Candidate->ActiveArea.PosY - Current->ActiveArea.PosY))
        return Best;
    if (!(Best->ActiveArea.Y1 < Current->ActiveArea.Y1))
        return Candidate;
    return PickCloser(Current, Best, Candidate, OverlapsX);
}

// 0x0023fe5f
static FMenuActiveWidget* NextDown(FMenuActiveWidget* Current, FMenuActiveWidget* Best, FMenuActiveWidget* Candidate)
{
    if (!(Current->ActiveArea.Y2 < Candidate->ActiveArea.Y2))
        return Best;
    if (0.01f > Abs(Candidate->ActiveArea.PosY - Current->ActiveArea.PosY))
        return Best;
    if (!(Current->ActiveArea.Y2 < Best->ActiveArea.Y2))
        return Candidate;
    return PickCloser(Current, Best, Candidate, OverlapsX);
}

// whether the controller can move focus onto the widget
static UBOOL CanFocus(const FMenuActiveWidget* W)
{
    return !W->bHidden && !W->bDisabled && !W->bIgnoreController;
}

void AMenuBase::FocusOnWidget(FMenuActiveWidget* Widget, UStructProperty* Prop, UBOOL bMoveMouse)
{
    FMenuActiveWidget* Old = WidgetInFocus;
    UStructProperty* OldProp = StructInFocus;
    MouseRepeatDelayCurrent = 0.f;
    if (Old == Widget)
        return;
    if (Old)
    {
        if (Old->bStickyDrawFocus)
            Old->bDrawFocused = 1;
        Old->bHasFocus = 0;
        DispatchCallback(Old->OnBlur, FName(TEXT("OnBlur"), FNAME_Add), OldProp->GetFName(), Old->ContextID);
        if (IsMenuClass(OldProp, FName(NAME_MenuEditBox)))
            OnBlur((FMenuEditBox*)Old, OldProp->GetFName());
        else if (IsMenuClass(OldProp, FName(NAME_MenuBindingBox)))
            OnBlur((FMenuBindingBox*)Old, OldProp->GetFName());
    }
    if (!Widget)
    {
        WidgetInFocus = NULL;
        StructInFocus = NULL;
    }
    else
    {
        AMenuBase* Default = (AMenuBase*)GetClass()->GetDefaultObject();
        HelpTextStateDelays[HelpTextState] = Default->HelpTextStateDelays[HelpTextState];
        HelpTextState = 0;
        if (!Prop)
            Prop = FindStructProperty(Widget);
        Widget->bHasFocus = 1;
        WidgetInFocus = Widget;
        StructInFocus = Prop;
        if (bMoveMouse && !bDeferAutoFocus)
        {
            const FRenderBounds& Area = Widget->ActiveArea;
            if (Area.X1 == 0.f && Area.X2 == 0.f && Area.Y1 == 0.f && Area.Y2 == 0.f)
            {
                bDeferAutoFocus = 1;
                bDeferAutoFocusMouseMove = 1;
            }
            else
            {
                MouseX = (Area.X2 + Area.X1) * CanvasSizeX * 0.5f;
                MouseY = (Area.Y2 + Area.Y1) * CanvasSizeY * 0.5f;
                // edit boxes put the cursor near their right end
                if (IsMenuClass(Widget, FName(NAME_MenuEditBox)))
                    MouseX += (Area.X2 - Area.X1) * CanvasSizeX * 0.45f;
                SetMousePos((INT)MouseX, (INT)MouseY);
            }
        }
        DispatchCallback(Widget->OnFocus, FName(TEXT("OnFocus"), FNAME_Add), Prop->GetFName(), Widget->ContextID);
        if (IsMenuClass(Prop, FName(NAME_MenuEditBox)))
            OnFocus((FMenuEditBox*)Widget, Prop->GetFName());
        else if (IsMenuClass(Prop, FName(NAME_MenuBindingBox)))
            OnFocus((FMenuBindingBox*)Widget, Prop->GetFName());
    }
    eventOnFocusChange();
}

void AMenuBase::FocusOnSomething()
{
    for (TFieldIterator<UProperty> It(GetClass()); It; ++It)
    {
        if (It->Category == FName(NAME_MenuDefault))
            continue;
        UStructProperty* Prop = Cast<UStructProperty>(*It);
        if (!Prop)
            continue;
        if (IsMenuClass(Prop, FName(NAME_MenuActiveWidget)))
        {
            for (INT i = 0; i < Prop->ArrayDim; i++)
            {
                FMenuActiveWidget* W = (FMenuActiveWidget*)((BYTE*)this + Prop->Offset + i * Prop->GetElementSize());
                if (CanFocus(W))
                {
                    FocusOnWidget(W, Prop, 1);
                    return;
                }
            }
        }
        else if (IsMenuClass(Prop, FName(NAME_MenuStringList)))
        {
            for (INT i = 0; i < Prop->ArrayDim; i++)
            {
                FMenuStringList* List = (FMenuStringList*)((BYTE*)this + Prop->Offset + i * Prop->GetElementSize());
                for (INT j = 0; j < List->Items.Num(); j++)
                {
                    if (CanFocus(&List->Items[j]))
                    {
                        FocusOnWidget(&List->Items[j], NULL, 1);
                        return;
                    }
                }
            }
        }
    }
    FocusOnWidget(NULL, NULL, 1);
}

void AMenuBase::FocusOnNextWidget(UStruct* Struct, BYTE* Data,
    FMenuActiveWidget* (*Compare)(FMenuActiveWidget*, FMenuActiveWidget*, FMenuActiveWidget*),
    FMenuActiveWidget* Current, FMenuActiveWidget*& Best, UStructProperty*& BestProp, FMenuCheckBox*& BestCheck)
{
    for (TFieldIterator<UProperty> It(Struct); It; ++It)
    {
        if (It->Category == FName(NAME_MenuDefault))
            continue;
        UStructProperty* Prop = Cast<UStructProperty>(*It);
        if (!Prop)
            continue;
        if (IsMenuClass(Prop, FName(NAME_MenuActiveWidget)))
        {
            for (INT i = 0; i < Prop->ArrayDim; i++)
            {
                FMenuActiveWidget* W = (FMenuActiveWidget*)(Data + Prop->Offset + i * Prop->GetElementSize());
                if (!CanFocus(W) || W == Current)
                    continue;
                Best = Compare(Current, Best, W);
                if (Best == W)
                {
                    BestProp = Prop;
                    if (IsMenuClass(Best, FName(NAME_MenuCheckBox)))
                        BestCheck = (FMenuCheckBox*)W;
                }
            }
        }
        else if (IsMenuClass(Prop, FName(NAME_MenuStringList)))
        {
            for (INT i = 0; i < Prop->ArrayDim; i++)
            {
                FMenuStringList* List = (FMenuStringList*)(Data + Prop->Offset + i * Prop->GetElementSize());
                for (INT j = 0; j < List->Items.Num(); j++)
                {
                    FMenuActiveWidget* W = &List->Items[j];
                    if (!CanFocus(W) || W == Current)
                        continue;
                    Best = Compare(Current, Best, W);
                    if (Best == W)
                        BestProp = NULL;
                }
            }
        }
        else
        {
            for (INT i = 0; i < Prop->ArrayDim; i++)
                FocusOnNextWidget(Prop->Struct, Data + Prop->Offset + i * Prop->GetElementSize(), Compare, Current, Best, BestProp, BestCheck);
        }
    }
}

void AMenuBase::FocusOnNextWidget(FMenuActiveWidget* (*Compare)(FMenuActiveWidget*, FMenuActiveWidget*, FMenuActiveWidget*),
    FMenuActiveWidget* (*Fallback)(FMenuActiveWidget*, FMenuActiveWidget*, FMenuActiveWidget*))
{
    UStructProperty* BestProp = NULL;
    FMenuCheckBox* BestCheck = NULL;
    FMenuActiveWidget* Current = WidgetInFocus;
    FMenuActiveWidget* Best = Current;
    if (!Current)
    {
        FocusOnSomething();
        return;
    }
    FocusOnNextWidget(GetClass(), (BYTE*)this, Compare, Current, Best, BestProp, BestCheck);
    FMenuCheckBox* CurrentCheck = IsMenuClass(StructInFocus, FName(NAME_MenuCheckBox)) ? (FMenuCheckBox*)WidgetInFocus : NULL;
    // moving into a radio group lands on its selected box
    if (BestCheck && BestCheck->Group != NAME_None && (!CurrentCheck || CurrentCheck->Group != BestCheck->Group))
    {
        for (TFieldIterator<UProperty> It(GetClass()); It; ++It)
        {
            if (It->Category == FName(NAME_MenuDefault))
                continue;
            UStructProperty* Prop = Cast<UStructProperty>(*It);
            if (!Prop || !IsMenuClass(Prop, FName(NAME_MenuCheckBox)))
                continue;
            for (INT i = 0; i < Prop->ArrayDim; i++)
            {
                FMenuCheckBox* Box = (FMenuCheckBox*)((BYTE*)this + Prop->Offset + i * Prop->GetElementSize());
                if (!Box->bHidden && !Box->bDisabled && Box->Group == BestCheck->Group && Box->bSelected)
                {
                    BestProp = Prop;
                    Best = Box;
                }
            }
        }
    }
    if (Best == Current)
    {
        BestProp = NULL;
        BestCheck = NULL;
        FocusOnNextWidget(GetClass(), (BYTE*)this, Fallback, Best, Best, BestProp, BestCheck);
        if (Best == Current)
            return;
        FMenuActiveWidget* Last;
        do
        {
            Last = Best;
            BestProp = NULL;
            BestCheck = NULL;
            FocusOnNextWidget(GetClass(), (BYTE*)this, Fallback, Best, Best, BestProp, BestCheck);
        } while (Best != Last);
    }
    FocusOnWidget(Best, BestProp, 1);
}

void AMenuBase::OnBlur(FMenuEditBox* EditBox, FName PropName)
{
    bRawKeyboardInput = 0;
    if (EditBox->MinLength > 0 && EditBox->Focused.Text.Len() < EditBox->MinLength)
    {
        EditBox->Blurred.Text = EditBox->TextBackup;
        EditBox->Focused.Text = EditBox->TextBackup;
    }
}

void AMenuBase::OnBlur(FMenuBindingBox* BindingBox, FName PropName)
{
    if (BindingBox->bSelected)
    {
        bRawKeyboardInput = 0;
        BindingBox->bSelected = 0;
        FString KeyName = Cast<UGameEngine>(GEngine)->GetLocalizedKeyName((BYTE)BindingBox->CurrentKey);
        BindingBox->Blurred.Text = KeyName;
        BindingBox->Focused.Text = KeyName;
    }
}

void AMenuBase::OnFocus(FMenuEditBox* EditBox, FName PropName)
{
    bRawKeyboardInput = 1;
    EditBox->TextBackup = EditBox->Blurred.Text;
}

void AMenuBase::OnFocus(FMenuBindingBox* BindingBox, FName PropName)
{
    DispatchCallback(BindingBox->OnAnim, FName(TEXT("OnAnim"), FNAME_Add), PropName, BindingBox->AnimationName);
}

void AMenuBase::SelectWidget(FMenuBindingBox* BindingBox, FName PropName)
{
    bRawKeyboardInput = 1;
    if (!BindingBox->bSelected)
    {
        BindingBox->bSelected = 1;
        BindingBox->Blurred.Text.GetCharArray().Empty();
        BindingBox->Focused.Text.GetCharArray().Empty();
    }
    else
        BindingBox->bSelected = 0;
}

// the xbox steps a widget parameter with no local copy and takes the address of the variable it names
#define P_GET_WIDGET(Type, Var) \
    GPropAddr = NULL; \
    Stack.Step(Stack.Object, NULL); \
    if (GPropObject) \
        GPropObject->NetDirty(GProperty); \
    Type* Var = (Type*)GPropAddr;

void AMenuBase::SelectWidget(FMenuCheckBox* CheckBox, FName PropName)
{
    if (CheckBox->Group == NAME_None)
    {
        CheckBox->bSelected = !CheckBox->bSelected;
        DispatchCallback(CheckBox->OnToggle, FName(TEXT("OnToggle"), FNAME_Add), PropName, CheckBox->ContextID);
    }
    else if (!CheckBox->bSelected)
    {
        CheckBox->bSelected = 1;
        DispatchCallback(CheckBox->OnToggle, FName(TEXT("OnToggle"), FNAME_Add), PropName, CheckBox->ContextID);
        DeSelectCheckboxes(GetClass(), (BYTE*)this, CheckBox);
    }
    DispatchCallback(CheckBox->OnSelect, FName(TEXT("OnSelect"), FNAME_Add), PropName, CheckBox->ContextID);
    eventOnSelectionChange();
}

void AMenuBase::SelectWidget(FMenuScrollBar* ScrollBar, FName PropName)
{
    // grabbing the thumb remembers where on it the mouse went down
    if (!ScrollBar->bSelected)
    {
        ScrollBar->ClickX = ScrollBar->Blurred.PosX - MouseX / CanvasSizeX;
        ScrollBar->ClickY = ScrollBar->Blurred.PosY - MouseY / CanvasSizeY;
    }
    SelectWidget((FMenuCheckBox*)ScrollBar, PropName);
}

void AMenuBase::SelectWidget(FMenuButtonEnum* ButtonEnum, FName PropName)
{
    if (ButtonEnum->Items.Num() && LastInputSource != 1)
        DispatchCallback(ButtonEnum->OnSelect, FName(TEXT("OnSelect"), FNAME_Add), PropName, ButtonEnum->ContextID);
}

void AMenuBase::SelectWidget(FMenuEditBox* EditBox, FName PropName)
{
    DispatchCallback(EditBox->OnSelect, FName(TEXT("OnSelect"), FNAME_Add), PropName, EditBox->ContextID);
    AMenuVirtualKeyboard* Keyboard = Cast<AMenuVirtualKeyboard>(XLevel->SpawnActor(VirtualKeyboardClass));
    if (!Keyboard)
    {
        GLog->Logf(NAME_Error, TEXT("Couldn't spawn keyboard <%s>"), VirtualKeyboardClass->GetName());
        return;
    }
    Keyboard->SetEditBox(EditBox);
    OverlayMenu(Keyboard, FString(TEXT("")));
}

void AMenuBase::SelectWidget(FMenuActiveWidget* Widget, UStructProperty* Prop)
{
    if (!Prop)
        Prop = FindStructProperty(Widget);
    if (IsMenuClass(Prop, FName(NAME_MenuScrollBar)))
        SelectWidget((FMenuScrollBar*)Widget, Prop->GetFName());
    else if (IsMenuClass(Prop, FName(NAME_MenuCheckBox)))
        SelectWidget((FMenuCheckBox*)Widget, Prop->GetFName());
    else if (IsMenuClass(Prop, FName(NAME_MenuButtonEnum)))
        SelectWidget((FMenuButtonEnum*)Widget, Prop->GetFName());
    else if (IsMenuClass(Prop, FName(NAME_MenuEditBox)))
        SelectWidget((FMenuEditBox*)Widget, Prop->GetFName());
    else if (IsMenuClass(Prop, FName(NAME_MenuBindingBox)))
        SelectWidget((FMenuBindingBox*)Widget, Prop->GetFName());
    else
        DispatchCallback(Widget->OnSelect, FName(TEXT("OnSelect"), FNAME_Add), Prop->GetFName(), Widget->ContextID);
    // a click can also grab a sticky scroll area
    FMenuScrollArea* Area;
    FName AreaName;
    FindActiveScrollArea(MouseX / CanvasSizeX, MouseY / CanvasSizeY, Area, AreaName, 1);
}

UBOOL AMenuBase::FindActiveScrollArea(FLOAT X, FLOAT Y, FMenuScrollArea*& Area, FName& PropName, UBOOL bClick)
{
    for (TFieldIterator<UProperty> It(GetClass()); It; ++It)
    {
        if (It->Category == FName(NAME_MenuDefault))
            continue;
        UStructProperty* Prop = Cast<UStructProperty>(*It);
        if (!Prop || !IsMenuClass(Prop, FName(NAME_MenuScrollArea)))
            continue;
        // first an area that already holds the scroll focus, then one under the point
        for (INT Pass = 0; Pass < 2; Pass++)
        {
            for (INT i = 0; i < Prop->ArrayDim; i++)
            {
                FMenuScrollArea* A = (FMenuScrollArea*)((BYTE*)this + Prop->Offset + i * Prop->GetElementSize());
                if (Pass == 0)
                {
                    if (A->bScrollFocus)
                    {
                        if (!bClick)
                        {
                            Area = A;
                            PropName = Prop->GetFName();
                            return 1;
                        }
                        A->bScrollFocus = 0;
                    }
                }
                else if ((bClick || !A->bStickyScrollFocus) && A->X1 <= X && X <= A->X2 && A->Y1 <= Y && Y <= A->Y2)
                {
                    Area = A;
                    PropName = Prop->GetFName();
                    if (A->bStickyScrollFocus)
                        A->bScrollFocus = 1;
                    return 1;
                }
            }
        }
    }
    return 0;
}

void AMenuVirtualKeyboard::SetEditBox(FMenuEditBox* EditBox)
{
    pEditBox = EditBox;
    InputText.Text = EditBox->Blurred.Text;
    MaxLength = EditBox->MaxLength;
    MinLength = EditBox->MinLength;
    bNoDigits = EditBox->FilterMode == 1;
    bNoSpaces = EditBox->bNoSpaces;
}

// 0x00242de5
void AMenuVirtualKeyboard::execUpdateEditBox(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (pEditBox)
    {
        pEditBox->Blurred.Text = InputText.Text;
        pEditBox->Focused.Text = InputText.Text;
    }
}

// 0x002422b7
void AMenuBase::execFocusOnWidget(FFrame& Stack, RESULT_DECL)
{
    P_GET_WIDGET(FMenuActiveWidget, Widget);
    P_FINISH;
    if (Widget->bHidden)
        GLog->Logf(NAME_Error, TEXT("Can't focus on hidden widgets!"));
    else if (Widget->bDisabled)
        GLog->Logf(NAME_Error, TEXT("Can't focus on disabled widgets!"));
    else
        FocusOnWidget(Widget, NULL, 1);
}

// 0x00242c76
void AMenuBase::execFocusOnNothing(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    FocusOnWidget(NULL, NULL, 0);
}

// 0x00242ca9
void AMenuBase::execSelectWidget(FFrame& Stack, RESULT_DECL)
{
    P_GET_WIDGET(FMenuActiveWidget, Widget);
    P_FINISH;
    if (Widget->bHidden)
        GLog->Logf(NAME_Error, TEXT("Can't select hidden widgets!"));
    else if (Widget->bDisabled)
        GLog->Logf(NAME_Error, TEXT("Can't select disabled widgets!"));
    else
        SelectWidget(Widget, (UStructProperty*)NULL);
}

// 0x00241c2d
void AMenuBase::execHandleInputLeft(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (!bAcceptInput)
        return;
    if (FMenuActiveWidget* W = WidgetInFocus)
    {
        FName PropName = StructInFocus ? StructInFocus->GetFName() : FName(NAME_None);
        if (DispatchCallback(W->OnLeft, FName(TEXT("OnLeft"), FNAME_Add), PropName, W->ContextID))
            return;
        if (IsMenuClass(W, FName(NAME_MenuButtonEnum)))
        {
            FMenuButtonEnum* E = (FMenuButtonEnum*)W;
            if (!E->Items.Num())
                return;
            PlaySound(SoundOnFocus, 1.f, 1.f);
            if (!E->bNoWrap)
            {
                if (--E->Current < 0)
                    E->Current = E->Items.Num() - 1;
            }
            else if (E->Current > 0)
                E->Current--;
            return;
        }
    }
    FocusOnNextWidget(NextLeft, NextRight);
}

// 0x00241d26
void AMenuBase::execHandleInputRight(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (!bAcceptInput)
        return;
    if (FMenuActiveWidget* W = WidgetInFocus)
    {
        FName PropName = StructInFocus ? StructInFocus->GetFName() : FName(NAME_None);
        if (DispatchCallback(W->OnRight, FName(TEXT("OnRight"), FNAME_Add), PropName, W->ContextID))
            return;
        if (IsMenuClass(W, FName(NAME_MenuButtonEnum)))
        {
            FMenuButtonEnum* E = (FMenuButtonEnum*)W;
            if (!E->Items.Num())
                return;
            PlaySound(SoundOnFocus, 1.f, 1.f);
            if (E->bNoWrap)
            {
                if (E->Current < E->Items.Num() - 1)
                    E->Current++;
            }
            else
                E->Current = (E->Current + 1) % E->Items.Num();
            return;
        }
    }
    FocusOnNextWidget(NextRight, NextLeft);
}

void AMenuBase::FocusOnNothing()
{
    FocusOnWidget(NULL, NULL, 0);
}

UBOOL AMenuBase::DispatchCallback(FName Callback, FName EventName, FName PropName, const FString& Parm)
{
    UFunction* Function = FindCallback(Callback, EventName, PropName);
    if (Function)
    {
        FString Parms = Parm;
        ProcessEvent(Function, &Parms);
    }
    return Function != NULL;
}

FString AMenuBase::GetKeyName(BYTE Key)
{
    FStringOutputDevice Out;
    XLevel->Engine->Client->Viewports[0]->Exec(*FString::Printf(TEXT("KEYNAME %d"), Key), Out);
    return FString(*Out);
}

FString AMenuBase::GetKeyAlias(const TCHAR* KeyName)
{
    FStringOutputDevice Out;
    XLevel->Engine->Client->Viewports[0]->Exec(*FString::Printf(TEXT("KEYBINDING %s"), KeyName), Out);
    return FString(*Out);
}

void AMenuBase::BindKey(const TCHAR* KeyName, const TCHAR* Alias)
{
    FStringOutputDevice Out;
    // unbind every key that already runs this alias
    for (INT Key = 0; Key < 255; Key++)
    {
        FString Name = GetKeyName((BYTE)Key);
        if (!Name.Len())
            continue;
        FString Current = GetKeyAlias(*Name);
        if (Current.Len() && !(Current != Alias))
            XLevel->Engine->Client->Viewports[0]->Exec(*FString::Printf(TEXT("SET INPUT %s"), *Name), Out);
    }
    XLevel->Engine->Client->Viewports[0]->Exec(*FString::Printf(TEXT("SET INPUT %s %s"), KeyName, Alias), Out);
}

void AMenuBase::UpdateBindingBoxes(FMenuBindingBox* Changed)
{
    for (TFieldIterator<UProperty> It(GetClass()); It; ++It)
    {
        UStructProperty* Prop = Cast<UStructProperty>(*It);
        if (!Prop || !IsMenuClass(Prop, FName(NAME_MenuBindingBox)))
            continue;
        for (INT i = 0; i < Prop->ArrayDim; i++)
        {
            FMenuBindingBox* Box = (FMenuBindingBox*)((BYTE*)this + Prop->Offset + i * Prop->GetElementSize());
            if (Box == Changed || Box->CurrentKey != Changed->CurrentKey)
                continue;
            // the xbox takes the name before clearing the key
            FString KeyName = Cast<UGameEngine>(GEngine)->GetLocalizedKeyName((BYTE)Box->CurrentKey);
            Box->CurrentKey = 0;
            Box->Blurred.Text = KeyName;
            Box->Focused.Text = KeyName;
        }
    }
}

// whether the character is a letter, counting the accented latin-1 letters the xbox font has
static UBOOL IsMenuLetter(BYTE Key)
{
    SBYTE c = (SBYTE)Key;
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
        || (c >= -0x20 && c <= -0x11) || (c >= -0xf && c <= -10) || (c >= -8 && c <= -3)
        || (c >= -0x40 && c <= -0x31) || (c >= -0x2f && c <= -0x2a) || (c >= -0x28 && c <= -0x23)
        || Key == 0x9a || Key == 0x9e || Key == 0xde || Key == 0x8a || Key == 0x8e || Key == 0xfe;
}

UBOOL AMenuBase::HandleInputKey(FMenuEditBox* EditBox, FName PropName, BYTE Key)
{
    if (Key < 0x20 && Key != 8)
        return 0;
    INT Len = EditBox->Blurred.Text.Len();
    if (Key == 8)
    {
        if (Len > 0)
        {
            EditBox->Blurred.Text = EditBox->Blurred.Text.Left(Len - 1);
            EditBox->Focused.Text = EditBox->Blurred.Text;
        }
    }
    else if (EditBox->MaxLength == 0 || Len < EditBox->MaxLength)
    {
        SBYTE c = (SBYTE)Key;
        UBOOL IsDigit = c >= '0' && c <= '9';
        // filter modes: 1 no digits, 2 no letters, 3 only letters, digits and spaces
        if ((!EditBox->bNoSpaces || !isspace(Key))
            && (EditBox->FilterMode != 1 || !IsDigit)
            && (EditBox->FilterMode != 2 || !IsMenuLetter(Key))
            && (EditBox->FilterMode != 3 || IsMenuLetter(Key) || IsDigit || isspace(Key)))
        {
            TCHAR Ch[2] = { (TCHAR)Key, 0 };
            EditBox->Blurred.Text += Ch;
            EditBox->Focused.Text = EditBox->Blurred.Text;
        }
    }
    return 1;
}

UBOOL AMenuBase::HandleInputKeyRaw(FMenuScrollArea* Area, FName PropName, BYTE Key)
{
    switch (Key)
    {
    case 0x21: // page up
    case 0x22: // page down
        if (!DispatchCallback(Key == 0x21 ? Area->OnScrollPageUp : Area->OnScrollPageDown,
                FName(Key == 0x21 ? TEXT("OnScrollPageUp") : TEXT("OnScrollPageDown"), FNAME_Add), PropName, -1))
            return 0;
        FocusOnWidget(NULL, NULL, 0);
        bDeferAutoFocus = 1;
        bDeferAutoFocusMouseMove = 0;
        return 1;
    case 0x23: // end
        return DispatchCallback(Area->OnScrollBottom, FName(TEXT("OnScrollBottom"), FNAME_Add), PropName, -1);
    case 0x24: // home
        return DispatchCallback(Area->OnScrollTop, FName(TEXT("OnScrollTop"), FNAME_Add), PropName, -1);
    }
    if (Key < 'A' || Key > 'Z')
        return 0;
    // letters build a queue the script can jump to
    KeyQueueTimeout = ((AMenuBase*)GetClass()->GetDefaultObject())->KeyQueueTimeout;
    KeyQueue += FString::Printf(TEXT("%c"), Key);
    return DispatchCallback(Area->OnScrollKey, FName(TEXT("OnScrollKey"), FNAME_Add), PropName, KeyQueue);
}

UBOOL AMenuBase::HandleInputKeyRaw(FMenuEditBox* EditBox, FName PropName, BYTE Key)
{
    if (Key == 0x1b) // escape
    {
        DispatchCallback(FName(TEXT("HandleInputBack"), FNAME_Add), FName(NAME_None), FName(NAME_None), -1);
        return 1;
    }
    if (Key != 0x0d) // enter
        return 0;
    if (!DispatchCallback(EditBox->OnSelect, FName(TEXT("OnSelect"), FNAME_Add), PropName, EditBox->ContextID))
    {
        // move on to the next widget in any direction
        FMenuActiveWidget* Old = WidgetInFocus;
        FocusOnNextWidget(NextDown, NextUp);
        if (Old == WidgetInFocus)
            FocusOnNextWidget(NextRight, NextLeft);
        if (Old == WidgetInFocus)
            FocusOnNextWidget(NextLeft, NextRight);
        if (Old == WidgetInFocus)
            FocusOnNextWidget(NextUp, NextDown);
    }
    return 1;
}

UBOOL AMenuBase::HandleInputKeyRaw(FMenuBindingBox* BindingBox, FName PropName, BYTE Key)
{
    FString Name;
    if (!BindingBox->bSelected)
        return 0;
    Name = GetKeyName(Key);
    if (!Name.Len())
        GLog->Logf(NAME_Error, TEXT("Can't decipher key 0x%02X for binding"), Key);
    else if (Key == 0xff)
        GLog->Logf(NAME_Error, TEXT("Can't localize key 0x%02X for binding"), Key);
    else
    {
        BindingBox->CurrentKey = Key;
        BindKey(*Name, *BindingBox->Alias);
        UpdateBindingBoxes(BindingBox);
    }
    FString KeyName = Cast<UGameEngine>(GEngine)->GetLocalizedKeyName((BYTE)BindingBox->CurrentKey);
    BindingBox->Blurred.Text = KeyName;
    BindingBox->Focused.Text = KeyName;
    BindingBox->bSelected = 0;
    bRawKeyboardInput = 0;
    DispatchCallback(BindingBox->OnSelect, FName(TEXT("OnSelect"), FNAME_Add), PropName, BindingBox->ContextID);
    return 1;
}

// 0x002414c3
void AMenuBase::execHandleInputKey(FFrame& Stack, RESULT_DECL)
{
    P_GET_BYTE(Key);
    P_FINISH;
    if (bAcceptInput)
    {
        if (WidgetInFocus && IsMenuClass(StructInFocus, FName(NAME_MenuEditBox))
            && HandleInputKey((FMenuEditBox*)WidgetInFocus, StructInFocus ? StructInFocus->GetFName() : FName(NAME_None), Key))
        {
            *(DWORD*)Result = 1;
            return;
        }
        if (DefaultFocusWidget && IsMenuClass(DefaultFocusStruct, FName(NAME_MenuEditBox))
            && HandleInputKey((FMenuEditBox*)DefaultFocusWidget, DefaultFocusStruct ? DefaultFocusStruct->GetFName() : FName(NAME_None), Key))
        {
            *(DWORD*)Result = 1;
            return;
        }
    }
    *(DWORD*)Result = 0;
}

// 0x0024279e
void AMenuBase::execHandleInputKeyRaw(FFrame& Stack, RESULT_DECL)
{
    P_GET_BYTE(Key);
    P_FINISH;
    if (bAcceptInput)
    {
        FMenuScrollArea* Area = NULL;
        FName AreaName;
        if (FindActiveScrollArea(MouseX / CanvasSizeX, MouseY / CanvasSizeY, Area, AreaName, 0)
            && HandleInputKeyRaw(Area, AreaName, Key))
        {
            *(DWORD*)Result = 1;
            return;
        }
        // the focused widget, then the default one
        for (INT Pass = 0; Pass < 2; Pass++)
        {
            FMenuActiveWidget* W = Pass == 0 ? WidgetInFocus : DefaultFocusWidget;
            UStructProperty* Prop = Pass == 0 ? StructInFocus : DefaultFocusStruct;
            if (!W)
                continue;
            FName PropName = Prop ? Prop->GetFName() : FName(NAME_None);
            if (IsMenuClass(Prop, FName(NAME_MenuBindingBox)) && HandleInputKeyRaw((FMenuBindingBox*)W, PropName, Key))
            {
                *(DWORD*)Result = 1;
                return;
            }
            if (IsMenuClass(Prop, FName(NAME_MenuEditBox)) && HandleInputKeyRaw((FMenuEditBox*)W, PropName, Key))
            {
                *(DWORD*)Result = 1;
                return;
            }
        }
    }
    *(DWORD*)Result = 0;
}

// 0x002425d3, shared with execHandleInputStart
void AMenuBase::execHandleInputSelect(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (bAcceptInput && WidgetInFocus)
        SelectWidget(WidgetInFocus, StructInFocus);
}

// 0x002425d3
void AMenuBase::execHandleInputStart(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (bAcceptInput && WidgetInFocus)
        SelectWidget(WidgetInFocus, StructInFocus);
}

// 0x00241e36
void AMenuBase::execHandleInputUp(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (!bAcceptInput)
        return;
    FMenuActiveWidget* W = WidgetInFocus;
    UStructProperty* Prop = StructInFocus;
    if (W)
    {
        // string list items carry MenuStringList in OnUp and scroll their list
        if (W->OnUp != FName(NAME_MenuStringList))
        {
            if (DispatchCallback(W->OnUp, FName(TEXT("OnUp"), FNAME_Add), Prop ? Prop->GetFName() : FName(NAME_None), W->ContextID))
                return;
        }
        else
        {
            FMenuStringList* List = (FMenuStringList*)FindContainingWidget(W);
            INT i = 0;
            while (i < List->Items.Num() && !List->Items[i].bHasFocus)
                i++;
            for (i--; i >= 0; i--)
                if (!List->Items[i].bIgnoreController && List->Items[i].Blurred.Text.Len())
                    break;
            FName PropName = Prop ? Prop->GetFName() : FName(NAME_None);
            if (i < 0)
            {
                DispatchCallback(FName(TEXT("ScrollHitTop"), FNAME_Add), FName(TEXT("ScrollHitTop"), FNAME_Add), PropName,
                    ((FMenuButtonText*)List->Items.GetData())->ContextID);
                return;
            }
            if (i < List->Position)
            {
                List->Position = i;
                LayoutMenuStringList(List);
            }
            FocusOnWidget(&List->Items[i], NULL, 1);
            DispatchCallback(List->OnScroll, FName(TEXT("OnScroll"), FNAME_Add), PropName, List->Items[i].ContextID);
            return;
        }
    }
    FocusOnNextWidget(NextUp, NextDown);
}

// 0x00241ff5
void AMenuBase::execHandleInputDown(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (!bAcceptInput)
        return;
    FMenuActiveWidget* W = WidgetInFocus;
    UStructProperty* Prop = StructInFocus;
    if (W)
    {
        if (W->OnDown != FName(NAME_MenuStringList))
        {
            if (DispatchCallback(W->OnDown, FName(TEXT("OnDown"), FNAME_Add), Prop ? Prop->GetFName() : FName(NAME_None), W->ContextID))
                return;
        }
        else
        {
            FMenuStringList* List = (FMenuStringList*)FindContainingWidget(W);
            INT Num = List->Items.Num();
            INT i = 0;
            while (i < Num && !List->Items[i].bHasFocus)
                i++;
            for (i++; i < Num; i++)
                if (!List->Items[i].bIgnoreController && List->Items[i].Blurred.Text.Len())
                    break;
            FName PropName = Prop ? Prop->GetFName() : FName(NAME_None);
            if (i >= Num)
            {
                DispatchCallback(FName(TEXT("ScrollHitBottom"), FNAME_Add), FName(TEXT("ScrollHitBottom"), FNAME_Add), PropName,
                    ((FMenuButtonText*)List->Items.GetData())[Num - 1].ContextID);
                return;
            }
            if (List->Position + List->DisplayCount - 1 < i)
            {
                List->Position = i - List->DisplayCount + 1;
                LayoutMenuStringList(List);
            }
            FocusOnWidget(&List->Items[i], NULL, 1);
            DispatchCallback(List->OnScroll, FName(TEXT("OnScroll"), FNAME_Add), PropName, List->Items[i].ContextID);
            return;
        }
    }
    FocusOnNextWidget(NextDown, NextUp);
}

void AMenuBase::LayoutMenuStringList(FMenuStringList* List)
{
    INT Focused = -1;
    if (!List->Items.Num())
        return;
    for (INT i = 0; i < List->Items.Num(); i++)
    {
        if (List->Items[i].bHasFocus)
        {
            Focused = i;
            FocusOnNothing();
            break;
        }
    }
    INT Num = List->Items.Num();
    if (Num < List->Position + List->DisplayCount)
        List->Position = Num - List->DisplayCount;
    if (List->Position < 0)
        List->Position = 0;
    INT First = List->Position;
    INT Last = List->DisplayCount - 1 + First;
    if (Num - 1 < Last)
        Last = Num - 1;
    if (Last < First)
        Last = First;
    for (INT i = 0; i < First; i++)
        List->Items[i].bHidden = 1;
    FLOAT Steps = (FLOAT)(List->DisplayCount - 1);
    FLOAT StepX = (List->PosX2 - List->PosX1) / Steps;
    FLOAT StepY = (List->PosY2 - List->PosY1) / Steps;
    INT i = First;
    for (; i <= Last; i++)
    {
        FLOAT X = (FLOAT)(i - First) * StepX + List->PosX1;
        FLOAT Y = (FLOAT)(i - First) * StepY + List->PosY1;
        FMenuButtonText& Item = List->Items[i];
        // the item keeps its text, state and context; the rest comes from the template
        FString BlurredText = Item.Blurred.Text;
        FString FocusedText = Item.Focused.Text;
        INT bIgnoreController = Item.bIgnoreController;
        INT bDisabled = Item.bDisabled;
        INT ContextID = Item.ContextID;
        Item = List->Template;
        Item.Blurred.Text = BlurredText;
        Item.Focused.Text = FocusedText;
        Item.bIgnoreController = bIgnoreController;
        Item.ContextID = ContextID;
        Item.bDisabled = bDisabled;
        Item.Blurred.PosX = X;
        Item.Blurred.PosY = Y;
        Item.Focused.PosX = X;
        Item.Focused.PosY = Y;
        if (!Item.bRelativeBackgroundCoords)
        {
            Item.BackgroundBlurred.PosX = List->Template.BackgroundBlurred.PosX;
            Item.BackgroundBlurred.PosY = List->Template.BackgroundBlurred.PosY;
            Item.BackgroundFocused.PosX = List->Template.BackgroundFocused.PosX;
            Item.BackgroundFocused.PosY = List->Template.BackgroundFocused.PosY;
        }
        memset(&Item.ActiveArea, 0, sizeof(FRenderBounds));
    }
    for (; i < List->Items.Num(); i++)
        List->Items[i].bHidden = 1;
    // the visible items scroll the list instead of moving focus
    for (INT j = First; j <= Last; j++)
    {
        List->Items[j].OnUp = FName(NAME_MenuStringList);
        List->Items[j].OnDown = FName(NAME_MenuStringList);
    }
    if (First <= Focused && Focused <= Last)
        FocusOnWidget(&List->Items[Focused], NULL, 1);
}

// 0x0023da05
void AMenuBase::execLayoutMenuStringList(FFrame& Stack, RESULT_DECL)
{
    P_GET_WIDGET(FMenuStringList, StringList);
    P_FINISH;
    LayoutMenuStringList(StringList);
}

// 0x00242962
void AMenuBase::execHandleInputMouseDown(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (!bAcceptInput)
        return;
    UBOOL bDoubleClick;
    if (DoubleClickTime <= ClickTime || ClickWidget != WidgetInFocus)
    {
        bDoubleClick = 0;
        ClickTime = 0.f;
    }
    else
        bDoubleClick = 1;
    if (!WidgetInFocus)
        return;
    MouseRepeatDelayCurrent = MouseRepeatDelayInitial;
    ClickWidget = WidgetInFocus;
    SelectWidget(WidgetInFocus, StructInFocus);
    if (WidgetInFocus && bDoubleClick)
        DispatchCallback(WidgetInFocus->OnDoubleClick, FName(TEXT("OnDoubleClick"), FNAME_Add),
            StructInFocus ? StructInFocus->GetFName() : FName(NAME_None), WidgetInFocus->ContextID);
    // only scroll bars and binding boxes repeat while the button is held
    if (StructInFocus)
    {
        if (!IsMenuClass(StructInFocus, FName(NAME_MenuScrollBar)) && !IsMenuClass(StructInFocus, FName(NAME_MenuBindingBox)))
            return;
        MouseRepeatDelayCurrent = 0.f;
    }
}

// 0x00242a8b
void AMenuBase::execHandleInputMouseUp(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (!bAcceptInput)
        return;
    // letting go of a held scroll bar thumb releases it
    if (WidgetInFocus && StructInFocus && IsMenuClass(StructInFocus, FName(NAME_MenuScrollBar))
        && ((FMenuScrollBar*)WidgetInFocus)->bSelected)
        SelectWidget(WidgetInFocus, StructInFocus);
    MouseRepeatDelayCurrent = 0.f;
}

// 0x00240c94
void AMenuBase::execHandleInputMouseMove(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
}

// 0x00242b16
void AMenuBase::execHandleInputWheelUp(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    FMenuScrollArea* Area = NULL;
    FName AreaName;
    if (!FindActiveScrollArea(MouseX / CanvasSizeX, MouseY / CanvasSizeY, Area, AreaName, 0))
    {
        *(DWORD*)Result = 0;
        return;
    }
    DispatchCallback(Area->OnScrollLineUp, FName(TEXT("OnScrollLineUp"), FNAME_Add), AreaName, -1);
    FocusOnWidget(NULL, NULL, 0);
    bDeferAutoFocus = 1;
    bDeferAutoFocusMouseMove = 0;
    *(DWORD*)Result = 1;
}

// 0x00242bc6
void AMenuBase::execHandleInputWheelDown(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    FMenuScrollArea* Area = NULL;
    FName AreaName;
    if (!FindActiveScrollArea(MouseX / CanvasSizeX, MouseY / CanvasSizeY, Area, AreaName, 0))
    {
        *(DWORD*)Result = 0;
        return;
    }
    DispatchCallback(Area->OnScrollLineDown, FName(TEXT("OnScrollLineDown"), FNAME_Add), AreaName, -1);
    FocusOnWidget(NULL, NULL, 0);
    bDeferAutoFocus = 1;
    bDeferAutoFocusMouseMove = 0;
    *(DWORD*)Result = 1;
}

// 0x00242d3d
void AMenuBase::execSetDefaultFocusWidget(FFrame& Stack, RESULT_DECL)
{
    P_GET_WIDGET(FMenuActiveWidget, Widget);
    P_FINISH;
    if (Widget->bHidden)
        GLog->Logf(NAME_Error, TEXT("Can't auto-focus on hidden widgets!"));
    else if (Widget->bDisabled)
        GLog->Logf(NAME_Error, TEXT("Can't auto-focus on disabled widgets!"));
    else
        SelectWidget(Widget, (UStructProperty*)NULL);
    DefaultFocusWidget = Widget;
    DefaultFocusStruct = FindStructProperty(Widget);
}

// 0x00240cb6
void AMenuBase::execDeSelectCheckbox(FFrame& Stack, RESULT_DECL)
{
    P_GET_WIDGET(FMenuCheckBox, CheckBox);
    P_FINISH;
    if (CheckBox->bSelected)
    {
        CheckBox->bSelected = 0;
        DispatchCallback(CheckBox->OnToggle, FName(TEXT("OnToggle"), FNAME_Add), FName(NAME_None), CheckBox->ContextID);
    }
}

// 0x0023ff25
void AMenuBase::execClearListStickyFocus(FFrame& Stack, RESULT_DECL)
{
    P_GET_WIDGET(FMenuStringList, List);
    P_FINISH;
    for (INT i = 0; i < List->Items.Num(); i++)
        List->Items[i].bDrawFocused = 0;
}

void AMenuBase::Spawned()
{
    WidgetInFocus = NULL;
    StructInFocus = NULL;
    WidgetInAutoFocus = NULL;
    StructInAutoFocus = NULL;
    CheckLocked();
    CheckPlatform();
    CheckForAutoFocus();
    InterpolateDefaultProperties();
    FillDownDefaultProperties();
    FillAcrossDefaultProperties();
    CopyMenuDefaultProperties();
    FillInDefaultProperties();
    if (!WidgetInFocus && !WidgetInAutoFocus)
        FocusOnSomething();
}

void AMenuBase::CheckLocked()
{
    // the xbox reads +0x11c of the level's engine, GEntry of a game engine
    if (!static_cast<UGameEngine*>(XLevel->Engine)->GEntry)
        return;
    for (TFieldIterator<UProperty> It(GetClass()); It; ++It)
    {
        UStructProperty* Prop = Cast<UStructProperty>(*It);
        if (!Prop || !IsMenuClass(Prop, FName(NAME_MenuWidgetBase)))
            continue;
        for (INT i = 0; i < Prop->ArrayDim; i++)
        {
            FMenuWidgetBase* W = (FMenuWidgetBase*)((BYTE*)this + Prop->Offset + i * Prop->GetElementSize());
            if (W->bLocked)
                W->bHidden = 1;
        }
    }
}

void AMenuBase::CheckPlatform()
{
    for (TFieldIterator<UProperty> It(GetClass()); It; ++It)
    {
        UStructProperty* Prop = Cast<UStructProperty>(*It);
        if (!Prop || !IsMenuClass(Prop, FName(NAME_MenuWidgetBase)))
            continue;
        for (INT i = 0; i < Prop->ArrayDim; i++)
        {
            FMenuWidgetBase* W = (FMenuWidgetBase*)((BYTE*)this + Prop->Offset + i * Prop->GetElementSize());
            if (W->Platform == 1)
                W->bHidden = 1;
        }
    }
}

void AMenuBase::CheckForAutoFocus()
{
    UBOOL bFound = 0;
    for (TFieldIterator<UProperty> It(GetClass()); It; ++It)
    {
        if (It->Category == FName(NAME_MenuDefault))
            continue;
        UStructProperty* Prop = Cast<UStructProperty>(*It);
        if (!Prop)
            continue;
        if (IsMenuClass(Prop, FName(NAME_MenuActiveWidget)))
        {
            for (INT i = 0; i < Prop->ArrayDim; i++)
            {
                FMenuActiveWidget* W = (FMenuActiveWidget*)((BYTE*)this + Prop->Offset + i * Prop->GetElementSize());
                if (CanFocus(W) && W->bHasFocus)
                {
                    W->bHasFocus = 0;
                    if (!bFound)
                    {
                        WidgetInAutoFocus = W;
                        StructInAutoFocus = Prop;
                        bFound = 1;
                    }
                }
            }
        }
        else if (IsMenuClass(Prop, FName(NAME_MenuStringList)))
        {
            for (INT i = 0; i < Prop->ArrayDim; i++)
            {
                FMenuStringList* List = (FMenuStringList*)((BYTE*)this + Prop->Offset + i * Prop->GetElementSize());
                for (INT j = 0; j < List->Items.Num(); j++)
                {
                    FMenuActiveWidget* W = &List->Items[j];
                    if (CanFocus(W) && W->bHasFocus)
                    {
                        W->bHasFocus = 0;
                        if (!bFound)
                        {
                            WidgetInAutoFocus = W;
                            StructInAutoFocus = NULL;
                            bFound = 1;
                        }
                    }
                }
            }
        }
    }
}

// 0x00242fb7
static UBOOL MemoryIsZero(const void* Data, INT Size)
{
    const BYTE* p = (const BYTE*)Data;
    while (Size-- > 0)
        if (*p++)
            return 0;
    return 1;
}

UBOOL AMenuBase::ContainsMenuClass(UStructProperty* Prop)
{
    if (IsMenuClass(Prop, FName(NAME_MenuWidgetBase)))
        return 1;
    for (TFieldIterator<UProperty> It(Prop->Struct); It; ++It)
    {
        UStructProperty* Sub = Cast<UStructProperty>(*It);
        if (Sub && ContainsMenuClass(Sub))
            return 1;
    }
    return 0;
}

void AMenuBase::CopyDefaultProperties(UProperty* Prop, BYTE* Dest, BYTE* Src)
{
    UStructProperty* StructProp = Cast<UStructProperty>(Prop);
    UArrayProperty* ArrayProp = Cast<UArrayProperty>(Prop);
    const TCHAR* Name = Prop->GetName();
    if (!appStricmp(Name, TEXT("Platform")) || !appStricmp(Name, TEXT("bLocked"))
        || !appStricmp(Name, TEXT("bHidden")) || !appStricmp(Name, TEXT("AnimationName")) || ArrayProp)
        return;
    UBOOL bZero = MemoryIsZero(Dest, Prop->GetElementSize());
    if (!StructProp)
    {
        if (bZero)
            Prop->CopySingleValue(Dest, Src, NULL);
        return;
    }
    // a set plain struct is a value of its own; anything else is filled field by field
    if (!bZero)
    {
        FName StructName = StructProp->Struct->GetFName();
        if (StructName == FName(NAME_Vector) || StructName == FName(NAME_Color)
            || StructName == FName(NAME_Rotator) || StructName == FName(NAME_Plane))
            return;
    }
    for (TFieldIterator<UProperty> It(StructProp->Struct); It; ++It)
        for (INT i = 0; i < It->ArrayDim; i++)
            CopyDefaultProperties(*It, Dest + It->Offset + i * It->GetElementSize(), Src + It->Offset + i * It->GetElementSize());
}

void AMenuBase::FillDownDefaultProperties(UStruct* Struct, BYTE* Data)
{
    for (TFieldIterator<UProperty> It(Struct); It; ++It)
    {
        UStructProperty* Prop = Cast<UStructProperty>(*It);
        if (!Prop)
            continue;
        if (ContainsMenuClass(Prop))
        {
            if (Prop->ArrayDim < 2)
                continue;
            for (INT i = 1; i < Prop->ArrayDim; i++)
                CopyDefaultProperties(Prop, Data + Prop->Offset + i * Prop->GetElementSize(), Data + Prop->Offset);
        }
        if (!IsMenuClass(Prop, FName(NAME_MenuWidgetBase)))
            for (INT i = 0; i < Prop->ArrayDim; i++)
                FillDownDefaultProperties(Prop->Struct, Data + Prop->Offset + i * Prop->GetElementSize());
    }
}

void AMenuBase::FillDownDefaultProperties()
{
    FillDownDefaultProperties(GetClass(), (BYTE*)this);
}

// 0x00243828. a zero Value placed Index steps from First, a step being Second - First or the even split up to Last.
static void InterpolateFloat(INT Index, INT Count, FLOAT* Value, FLOAT First, FLOAT Second, FLOAT Last)
{
    if (*Value != 0.f || First == 0.f)
        return;
    FLOAT Step;
    if (Second != 0.f)
        Step = Second - First;
    else if (Last != 0.f)
        Step = (Last - First) / (FLOAT)(Count - 1);
    else
        return;
    *Value = Step * (FLOAT)Index + First;
}

void AMenuBase::InterpolateDefaultProperties(UProperty* Prop, INT Index, INT Count, BYTE* Value, BYTE* First, BYTE* Second, BYTE* Last)
{
    if (Prop->IsA(UFloatProperty::StaticClass()))
    {
        if (Prop->GetFName() == FName(TEXT("PosX"), FNAME_Add) || Prop->GetFName() == FName(TEXT("PosY"), FNAME_Add))
        {
            InterpolateFloat(Index, Count, (FLOAT*)Value, *(FLOAT*)First, *(FLOAT*)Second, *(FLOAT*)Last);
            return;
        }
    }
    UStructProperty* StructProp = Cast<UStructProperty>(Prop);
    if (!StructProp)
        return;
    for (TFieldIterator<UProperty> It(StructProp->Struct); It; ++It)
    {
        for (INT i = 0; i < It->ArrayDim; i++)
        {
            INT Off = It->Offset + i * It->GetElementSize();
            InterpolateDefaultProperties(*It, Index, Count, Value + Off, First + Off, Second + Off, Last + Off);
        }
    }
}

void AMenuBase::InterpolateDefaultProperties(UStruct* Struct, BYTE* Data)
{
    for (TFieldIterator<UProperty> It(Struct); It; ++It)
    {
        UStructProperty* Prop = Cast<UStructProperty>(*It);
        if (!Prop)
            continue;
        if (ContainsMenuClass(Prop))
        {
            if (Prop->ArrayDim < 2)
                continue;
            INT Size = Prop->GetElementSize();
            BYTE* First = Data + Prop->Offset;
            BYTE* Second = First + Size;
            BYTE* Last = Data + Prop->Offset + Size * (Prop->ArrayDim - 1);
            INT Visible = 0;
            for (INT i = 0; i < Prop->ArrayDim; i++)
            {
                BYTE* Element = Data + Prop->Offset + i * Size;
                if (!((FMenuWidgetBase*)Element)->bHidden)
                    InterpolateDefaultProperties(Prop, Visible++, Prop->ArrayDim, Element, First, Second, Last);
            }
        }
        if (!IsMenuClass(Prop, FName(NAME_MenuWidgetBase)))
            for (INT i = 0; i < Prop->ArrayDim; i++)
                InterpolateDefaultProperties(Prop->Struct, Data + Prop->Offset + i * Prop->GetElementSize());
    }
}

void AMenuBase::InterpolateDefaultProperties()
{
    InterpolateDefaultProperties(GetClass(), (BYTE*)this);
}

void AMenuBase::FillAcrossDefaultProperties(UProperty* Prop, BYTE* Data)
{
    UStructProperty* StructProp = Cast<UStructProperty>(Prop);
    if (!StructProp)
        return;
    UProperty* Blurred = FindSubProp(StructProp, FName(TEXT("Blurred"), FNAME_Add));
    UProperty* Focused = FindSubProp(StructProp, FName(TEXT("Focused"), FNAME_Add));
    UProperty* SelectedFocused = FindSubProp(StructProp, FName(TEXT("SelectedFocused"), FNAME_Add));
    UProperty* SelectedBlurred = FindSubProp(StructProp, FName(TEXT("SelectedBlurred"), FNAME_Add));
    UProperty* BackgroundBlurred = FindSubProp(StructProp, FName(TEXT("BackgroundBlurred"), FNAME_Add));
    UProperty* BackgroundFocused = FindSubProp(StructProp, FName(TEXT("BackgroundFocused"), FNAME_Add));
    UProperty* BackgroundSelected = FindSubProp(StructProp, FName(TEXT("BackgroundSelected"), FNAME_Add));
    // copies From into To element by element; the element count is To's except where noted
    auto Fill = [&](UProperty* From, UProperty* To, INT Count)
    {
        for (INT i = 0; i < Count; i++)
            CopyDefaultProperties(From, Data + To->Offset + i * From->GetElementSize(), Data + From->Offset + i * From->GetElementSize());
    };
    if (Blurred)
    {
        if (Focused)
            Fill(Blurred, Focused, Focused->ArrayDim);
        // the xbox counts Blurred's elements and steps SelectedBlurred with Blurred's size
        if (SelectedBlurred)
            for (INT i = 0; i < Blurred->ArrayDim; i++)
                CopyDefaultProperties(SelectedBlurred, Data + SelectedBlurred->Offset + i * Blurred->GetElementSize(),
                    Data + Blurred->Offset + i * Blurred->GetElementSize());
    }
    if (SelectedFocused && SelectedBlurred)
        Fill(SelectedBlurred, SelectedFocused, SelectedFocused->ArrayDim);
    if (BackgroundBlurred)
    {
        if (!BackgroundFocused)
            goto Recurse;
        Fill(BackgroundBlurred, BackgroundFocused, BackgroundFocused->ArrayDim);
    }
    if (BackgroundFocused && BackgroundSelected)
        Fill(BackgroundFocused, BackgroundSelected, BackgroundSelected->ArrayDim);
Recurse:
    for (TFieldIterator<UProperty> It(StructProp->Struct); It; ++It)
        for (INT i = 0; i < It->ArrayDim; i++)
            FillAcrossDefaultProperties(*It, Data + It->Offset + i * It->GetElementSize());
}

void AMenuBase::FillAcrossDefaultProperties()
{
    for (TFieldIterator<UProperty> It(GetClass()); It; ++It)
        for (INT i = 0; i < It->ArrayDim; i++)
            FillAcrossDefaultProperties(*It, (BYTE*)this + It->Offset + i * It->GetElementSize());
}

void AMenuBase::CopyMenuDefaultProperties(UProperty* Prop, BYTE* Data)
{
    if (Prop->Category == FName(NAME_MenuDefault))
        return;
    UStructProperty* StructProp = Cast<UStructProperty>(Prop);
    if (!StructProp)
        return;
    FMenuWidgetBase* Widget = (FMenuWidgetBase*)Data;
    if (IsMenuClass(StructProp, FName(NAME_MenuWidgetBase)) && Widget->Style != NAME_None)
    {
        FMenuWidgetBase* Template = FindWidget(Widget->Style);
        UStructProperty* TemplateProp = Template ? FindStructProperty(Template) : NULL;
        if (!Template || !TemplateProp)
            GLog->Logf(NAME_Error, TEXT("Can't find style template %s"), *Widget->Style);
        else if (StructProp->Struct->GetFName() == TemplateProp->Struct->GetFName())
            CopyDefaultProperties(StructProp, Data, (BYTE*)Template);
        else
            GLog->Logf(NAME_Error, TEXT("Can't use %s as a template for %s (%s is incompatible with %s)"),
                TemplateProp->GetName(), StructProp->GetName(), TemplateProp->Struct->GetName(), StructProp->Struct->GetName());
    }
    // checked in this order, so button enums take the button text defaults
    void* Default;
    if (IsMenuClass(StructProp, FName(NAME_MenuText)))
        Default = &DefaultMenuText;
    else if (IsMenuClass(StructProp, FName(NAME_MenuScrollBar)))
        Default = &DefaultMenuScrollBar;
    else if (IsMenuClass(StructProp, FName(NAME_MenuDecoText)))
        Default = &DefaultMenuDecoText;
    else if (IsMenuClass(StructProp, FName(NAME_MenuBindingBox)))
        Default = &DefaultMenuBindingBox;
    else if (IsMenuClass(StructProp, FName(NAME_MenuButtonSprite)))
        Default = &DefaultMenuButtonSprite;
    else if (IsMenuClass(StructProp, FName(NAME_MenuEditBox)))
        Default = &DefaultMenuEditBox;
    else if (IsMenuClass(StructProp, FName(NAME_MenuButtonText)))
        Default = &DefaultMenuButtonText;
    else if (IsMenuClass(StructProp, FName(NAME_MenuButtonEnum)))
        Default = &DefaultMenuButtonEnum;
    else if (IsMenuClass(StructProp, FName(NAME_MenuCheckBoxSprite)))
        Default = &DefaultMenuCheckBoxSprite;
    else if (IsMenuClass(StructProp, FName(NAME_MenuCheckBoxText)))
        Default = &DefaultMenuCheckBoxText;
    else if (IsMenuClass(StructProp, FName(NAME_MenuStringList)))
        Default = &DefaultMenuStringList;
    else
    {
        for (TFieldIterator<UProperty> It(StructProp->Struct); It; ++It)
            for (INT i = 0; i < It->ArrayDim; i++)
                CopyMenuDefaultProperties(*It, Data + It->Offset + i * It->GetElementSize());
        return;
    }
    CopyDefaultProperties(StructProp, Data, (BYTE*)Default);
}

void AMenuBase::CopyMenuDefaultProperties()
{
    for (TFieldIterator<UProperty> It(GetClass()); It; ++It)
        for (INT i = 0; i < It->ArrayDim; i++)
            CopyMenuDefaultProperties(*It, (BYTE*)this + It->Offset + i * It->GetElementSize());
}

void AMenuBase::FillInDefaultProperties(FMenuSprite* Sprite)
{
    if (!Sprite->WidgetTexture)
        Sprite->WidgetTexture = (UMaterial*)StaticFindObject(UTexture::StaticClass(), ANY_PACKAGE, TEXT("DefaultTexture"));
    if (Sprite->ScaleX == 0.f)
        Sprite->ScaleX = 1.f;
    if (Sprite->ScaleY == 0.f)
        Sprite->ScaleY = 1.f;
    if (!Sprite->RenderStyle)
        Sprite->RenderStyle = 5; // STY_Alpha
    if (!Sprite->DrawColor.R && !Sprite->DrawColor.G && !Sprite->DrawColor.B && !Sprite->DrawColor.A)
        Sprite->DrawColor.R = Sprite->DrawColor.G = Sprite->DrawColor.B = Sprite->DrawColor.A = 255;
}

void AMenuBase::FillInDefaultProperties(FMenuText* Text)
{
    if (Text->ScaleX == 0.f)
        Text->ScaleX = 1.f;
    if (Text->ScaleY == 0.f)
        Text->ScaleY = 1.f;
    if (!Text->RenderStyle)
        Text->RenderStyle = 5; // STY_Alpha
    if (!Text->DrawColor.R && !Text->DrawColor.G && !Text->DrawColor.B && !Text->DrawColor.A)
        Text->DrawColor.R = Text->DrawColor.G = Text->DrawColor.B = Text->DrawColor.A = 255;
}

void AMenuBase::FillInDefaultProperties(FMenuDecoText* DecoText)
{
    if (DecoText->ScaleX == 0.f)
        DecoText->ScaleX = 1.f;
    if (DecoText->ScaleY == 0.f)
        DecoText->ScaleY = 1.f;
    if (!DecoText->RenderStyle)
        DecoText->RenderStyle = 5; // STY_Alpha
    if (!DecoText->DrawColor.R && !DecoText->DrawColor.G && !DecoText->DrawColor.B && !DecoText->DrawColor.A)
        DecoText->DrawColor.R = DecoText->DrawColor.G = DecoText->DrawColor.B = DecoText->DrawColor.A = 255;
}

void AMenuBase::FillInDefaultProperties(FMenuButton* Button)
{
    if (MemoryIsZero(&Button->BackgroundBlurred, sizeof(FMenuSprite)))
        Button->BackgroundBlurred.bHidden = 1;
    if (MemoryIsZero(&Button->BackgroundFocused, sizeof(FMenuSprite)))
        Button->BackgroundFocused.bHidden = 1;
}

UBOOL AMenuBase::FillInBinding(FMenuBindingBox* BindingBox, BYTE Key)
{
    FString Name = GetKeyName(Key);
    if (!Name.Len())
        return 0;
    FString Alias = GetKeyAlias(*Name);
    if (!Alias.Len() || Alias != BindingBox->Alias)
        return 0;
    FString KeyName = Cast<UGameEngine>(GEngine)->GetLocalizedKeyName(Key);
    UBOOL bFound = KeyName.Len() != 0;
    if (bFound)
    {
        BindingBox->CurrentKey = Key;
        BindingBox->Blurred.Text = KeyName;
        BindingBox->Focused.Text = KeyName;
    }
    return bFound;
}

void AMenuBase::FillInDefaultProperties(FMenuBindingBox* BindingBox)
{
    if (!BindingBox->Alias.Len())
        return;
    INT Key;
    for (Key = 'A'; Key <= 'Z'; Key++)
        if (FillInBinding(BindingBox, Key))
            return;
    // space, tab, backspace, caps lock, escape and two xbox keys
    static const BYTE Singles[] = { 0x20, 0x09, 0x08, 0x14, 0x1b, 0xec, 0xed };
    for (INT i = 0; i < ARRAY_COUNT(Singles); i++)
        if (FillInBinding(BindingBox, Singles[i]))
            return;
    // arrows, digits, keypad digits, four xbox keys, function keys, then everything
    static const BYTE Ranges[][2] = { { 0x25, 0x28 }, { 0x30, 0x39 }, { 0x60, 0x69 }, { 0xe4, 0xe7 }, { 0x70, 0x87 }, { 0x00, 0xfe } };
    for (INT r = 0; r < ARRAY_COUNT(Ranges); r++)
        for (Key = Ranges[r][0]; Key <= Ranges[r][1]; Key++)
            if (FillInBinding(BindingBox, Key))
                return;
}

void AMenuBase::FillInDefaultProperties(UProperty* Prop, BYTE* Data)
{
    UStructProperty* StructProp = Cast<UStructProperty>(Prop);
    if (!StructProp)
        return;
    if (IsMenuClass(StructProp, FName(NAME_MenuSprite)))
        FillInDefaultProperties((FMenuSprite*)Data);
    else if (IsMenuClass(StructProp, FName(NAME_MenuText)))
        FillInDefaultProperties((FMenuText*)Data);
    else if (IsMenuClass(StructProp, FName(NAME_MenuDecoText)))
        FillInDefaultProperties((FMenuDecoText*)Data);
    else
    {
        if (IsMenuClass(StructProp, FName(NAME_MenuButton)))
            FillInDefaultProperties((FMenuButton*)Data);
        if (IsMenuClass(StructProp, FName(NAME_MenuBindingBox)))
            FillInDefaultProperties((FMenuBindingBox*)Data);
        for (TFieldIterator<UProperty> It(StructProp->Struct); It; ++It)
            for (INT i = 0; i < It->ArrayDim; i++)
                FillInDefaultProperties(*It, Data + It->Offset + i * It->GetElementSize());
    }
}

void AMenuBase::FillInDefaultProperties()
{
    for (TFieldIterator<UProperty> It(GetClass()); It; ++It)
        for (INT i = 0; i < It->ArrayDim; i++)
            FillInDefaultProperties(*It, (BYTE*)this + It->Offset + i * It->GetElementSize());
}

// spaces the visible widgets of an array Spacing apart, centred on Center; SetPos writes one widget's position
template<typename T, typename F>
static void CenterArrayOf(T* First, INT Count, FLOAT Spacing, FLOAT Center, F SetPos)
{
    FLOAT Visible = 0.f;
    for (INT i = 0; i < Count; i++)
        if (!First[i].bHidden)
            Visible += 1.f;
    FLOAT Index = 0.f;
    for (INT i = 0; i < Count; i++)
    {
        if (First[i].bHidden)
            continue;
        SetPos(First[i], (Index - (Visible - 1.f) * 0.5f) * Spacing + Center);
        Index += 1.f;
    }
}

// fits a border box's PosY and ScaleY around the visible widgets of an array, or hides it when none are
template<typename T, typename F>
static void FitBorderBoxOf(FMenuSprite* BorderBox, T* First, INT Count, FLOAT ExtraSpacing, F GetPos)
{
    T* Last = NULL;
    for (INT i = 0; i < Count; i++)
        if (!First[i].bHidden)
            Last = &First[i];
    if (!Last)
    {
        BorderBox->bHidden = 1;
        return;
    }
    BorderBox->bHidden = 0;
    T* Top = NULL;
    for (INT i = Count - 1; i >= 0; i--)
        if (!First[i].bHidden)
            Top = &First[i];
    BorderBox->PosY = (GetPos(*Last) + GetPos(*Top)) * 0.5f;
    BorderBox->ScaleY = ExtraSpacing * 2.f + Abs(GetPos(*Last) - GetPos(*Top));
}

// 0x0023eee9
void AMenuBase::execCenterArray(FFrame& Stack, RESULT_DECL)
{
    P_GET_WIDGET(FMenuWidgetBase, First);
    P_GET_FLOAT(Spacing);
    P_GET_FLOAT_OPTX(Center, 0.5f);
    P_FINISH;
    UStructProperty* Prop = FindStructProperty(First);
    if (!Prop)
    {
        GLog->Logf(NAME_Error, TEXT("Couldn't find struct for CenterArray"));
        return;
    }
    FName Kind = Prop->Struct->GetFName();
    INT Count = Prop->ArrayDim;
    if (Kind == FName(NAME_MenuButtonEnum)) // 0x0023dfac
        CenterArrayOf((FMenuButtonEnum*)First, Count, Spacing, Center, [](FMenuButtonEnum& W, FLOAT Y) { W.Blurred.PosY = Y; W.Focused.PosY = Y; });
    else if (Kind == FName(NAME_MenuButtonSprite)) // 0x0023e024
        CenterArrayOf((FMenuButtonSprite*)First, Count, Spacing, Center, [](FMenuButtonSprite& W, FLOAT Y) { W.Blurred.PosY = Y; W.Focused.PosY = Y; });
    else if (Kind == FName(NAME_MenuButtonText)) // 0x0023e09c
        CenterArrayOf((FMenuButtonText*)First, Count, Spacing, Center, [](FMenuButtonText& W, FLOAT Y) { W.Blurred.PosY = Y; W.Focused.PosY = Y; });
    else if (Kind == FName(NAME_MenuSprite)) // 0x0023e114
        CenterArrayOf((FMenuSprite*)First, Count, Spacing, Center, [](FMenuSprite& W, FLOAT Y) { W.PosY = Y; });
    else if (Kind == FName(NAME_MenuText)) // 0x0023e17c
        CenterArrayOf((FMenuText*)First, Count, Spacing, Center, [](FMenuText& W, FLOAT Y) { W.PosY = Y; });
    else
        GLog->Logf(NAME_Error, TEXT("CenterArray can't handle a %s"), Prop->Struct->GetName());
}

// 0x0023f0ac
void AMenuBase::execFitBorderBox(FFrame& Stack, RESULT_DECL)
{
    P_GET_WIDGET(FMenuSprite, BorderBox);
    P_GET_WIDGET(FMenuWidgetBase, First);
    P_GET_FLOAT_OPTX(ExtraSpacing, -1.f);
    P_FINISH;
    UStructProperty* Prop = FindStructProperty(First);
    if (!Prop)
    {
        GLog->Logf(NAME_Error, TEXT("Couldn't find struct for BorderBox"));
        return;
    }
    FName Kind = Prop->Struct->GetFName();
    INT Count = Prop->ArrayDim;
    if (Kind == FName(NAME_MenuButtonEnum)) // 0x0023e2a3
        FitBorderBoxOf(BorderBox, (FMenuButtonEnum*)First, Count, ExtraSpacing, [](FMenuButtonEnum& W) { return W.Blurred.PosY; });
    else if (Kind == FName(NAME_MenuButtonSprite)) // 0x0023e358
        FitBorderBoxOf(BorderBox, (FMenuButtonSprite*)First, Count, ExtraSpacing, [](FMenuButtonSprite& W) { return W.Blurred.PosY; });
    else if (Kind == FName(NAME_MenuButtonText)) // 0x0023e40d
        FitBorderBoxOf(BorderBox, (FMenuButtonText*)First, Count, ExtraSpacing, [](FMenuButtonText& W) { return W.Blurred.PosY; });
    else if (Kind == FName(NAME_MenuSprite)) // 0x0023e4c2
        FitBorderBoxOf(BorderBox, (FMenuSprite*)First, Count, ExtraSpacing, [](FMenuSprite& W) { return W.PosY; });
    else if (Kind == FName(NAME_MenuText)) // 0x0023e569
        FitBorderBoxOf(BorderBox, (FMenuText*)First, Count, ExtraSpacing, [](FMenuText& W) { return W.PosY; });
    else
        GLog->Logf(NAME_Error, TEXT("BorderBox can't handle a %s"), Prop->Struct->GetName());
}

UBOOL AMenuBase::Tick(FLOAT DeltaTime, ELevelTick TickType)
{
    ClickTime += DeltaTime;
    switch (CrossFadeDir)
    {
    case 0:
        break;
    case 1:
        CrossFadeLevel -= CrossFadeRate * DeltaTime;
        if (CrossFadeLevel < 0.f)
        {
            CrossFadeLevel = 0.f;
            CrossFadeDir = 0;
        }
        break;
    case 2:
        CrossFadeLevel += CrossFadeRate * DeltaTime;
        if (CrossFadeLevel > 1.f)
        {
            CrossFadeLevel = 1.f;
            CrossFadeDir = 0;
        }
        break;
    default:
        GLog->Logf(NAME_Error, TEXT("Unknown TransitionDir"));
    }
    switch (ModulateDir)
    {
    case 0:
        break;
    case 1:
        ModulateLevel -= ModulateRate * DeltaTime;
        if (ModulateLevel < ModulateMin)
        {
            ModulateLevel = ModulateMin;
            ModulateDir = 0;
        }
        break;
    case 2:
        ModulateLevel += ModulateRate * DeltaTime;
        if (ModulateLevel > 1.f)
        {
            ModulateLevel = 1.f;
            ModulateDir = 0;
        }
        break;
    default:
        GLog->Logf(NAME_Error, TEXT("Unknown ModulateDir"));
    }
    // a held button selects the focused widget again each repeat
    if (MouseRepeatDelayCurrent > 0.f)
    {
        MouseRepeatDelayCurrent -= DeltaTime;
        if (!bAcceptInput || !bHasFocus)
            MouseRepeatDelayCurrent = 0.f;
        else if (MouseRepeatDelayCurrent < 0.f)
        {
            MouseRepeatDelayCurrent = MouseRepeatDelaySubsequent;
            // the xbox also calls an empty function here (0x5ec28)
            if (WidgetInFocus)
                SelectWidget(WidgetInFocus, StructInFocus);
        }
    }
    TickHelpText(DeltaTime);
    if (KeyQueueTimeout > 0.f)
    {
        KeyQueueTimeout -= DeltaTime;
        if (KeyQueueTimeout < 0.f)
        {
            KeyQueueTimeout = 0.f;
            KeyQueue.GetCharArray().Empty();
        }
    }
    for (TFieldIterator<UProperty> It(GetClass()); It; ++It)
    {
        UStructProperty* Prop = Cast<UStructProperty>(*It);
        if (!Prop || Prop->Category == FName(NAME_MenuDefault))
            continue;
        for (INT i = 0; i < Prop->ArrayDim; i++)
        {
            BYTE* Data = (BYTE*)this + Prop->Offset + i * Prop->GetElementSize();
            if (IsMenuClass(Prop, FName(NAME_MenuDecoText)))
                Tick((FMenuDecoText*)Data, DeltaTime);
            else if (IsMenuClass(Prop, FName(NAME_MenuEditBox)))
                Tick((FMenuEditBox*)Data, DeltaTime);
            else if (IsMenuClass(Prop, FName(NAME_MenuMovie)))
                Tick((FMenuMovie*)Data, DeltaTime);
        }
    }
    return Super::Tick(DeltaTime, TickType);
}

void AMenuBase::TickHelpText(FLOAT DeltaTime)
{
    AMenuBase* Default = (AMenuBase*)GetClass()->GetDefaultObject();
    FMenuActiveWidget* W = WidgetInFocus;
    // state 0 waits, 1 fades in, 2 shows while the focus has help text, 3 fades out, 4 waits
    if (HelpTextState == 0 && W)
    {
        if (!*(*W->HelpText))
            HelpText.Text.GetCharArray().Empty();
        else
            HelpText.Text = W->HelpText;
    }
    if (HelpTextState == 2 && (!W || !*(*W->HelpText)))
    {
        HelpTextStateDelays[3] = Default->HelpTextStateDelays[3];
        HelpTextState = 3;
    }
    HelpTextStateDelays[HelpTextState] -= DeltaTime;
    FLOAT Opacity = 0.f;
    if (HelpTextStateDelays[HelpTextState] <= 0.f)
    {
        HelpTextStateDelays[HelpTextState] = Default->HelpTextStateDelays[HelpTextState];
        HelpTextState = (HelpTextState + 1) % 5;
    }
    UBOOL bShow = 0;
    switch (HelpTextState)
    {
    case 0:
    case 4:
        break;
    case 1:
        Opacity = 1.f - HelpTextStateDelays[1] / Default->HelpTextStateDelays[1];
        bShow = !(1e-8f > Opacity);
        break;
    case 2:
        Opacity = 1.f;
        bShow = 1;
        break;
    case 3:
        Opacity = HelpTextStateDelays[3] / Default->HelpTextStateDelays[3];
        bShow = !(1e-8f > Opacity);
        break;
    default:
        Opacity = 0.f;
    }
    if (bShow)
    {
        HelpText.DrawColor.A = (BYTE)(INT)((FLOAT)Default->HelpText.DrawColor.A * Opacity);
        HelpText.bHidden = 0;
    }
    else
        HelpText.bHidden = 1;
    HelpTextOpacity = HelpText.Text.Len() > 0 ? Opacity : 0.f;
}

void AMenuBase::Tick(FMenuEditBox* EditBox, FLOAT DeltaTime)
{
    if (EditBox->TimePerCursorBlink != 0.f)
    {
        EditBox->BlinkAccumulator += DeltaTime;
        if (EditBox->TimePerCursorBlink <= EditBox->BlinkAccumulator)
        {
            EditBox->BlinkAccumulator = 0.f;
            EditBox->bShowCursor = !EditBox->bShowCursor;
        }
    }
}

void AMenuBase::Tick(FMenuDecoText* DecoText, FLOAT DeltaTime)
{
    // reloads the UDecoText when its name changed (0x23f360), then advances the row and column by the
    // character, line feed, loop end and cursor blink times. the port has no UDecoText yet.
    NOT_DECOMPILED(0x0023f3da);
}

void AMenuBase::Tick(FMenuMovie* Movie, FLOAT DeltaTime)
{
    // ticks the movie texture (its vtable slot 0xc4) when there is one and a level flag at +0x3a8 is set.
    // the port's UMovieTexture has no such virtual yet.
    NOT_DECOMPILED(0x0023f339);
}

void AMenuBase::LayoutMenuScrollBar(FMenuScrollBar* ScrollBar, FLOAT Fraction)
{
    FLOAT Ratio = 1.f;
    if (ScrollBar->DisplayCount < ScrollBar->Length)
        Ratio = (FLOAT)ScrollBar->DisplayCount / (FLOAT)ScrollBar->Length;
    FLOAT H = (ScrollBar->PosY2 - ScrollBar->PosY1) * Ratio;
    FLOAT W = (ScrollBar->PosX2 - ScrollBar->PosX1) * Ratio;
    FLOAT X, Y;
    if (W <= 32.f)
    {
        // vertical
        if (H < ScrollBar->MinScaleY)
            H = ScrollBar->MinScaleY;
        Y = ScrollBar->PosY1 + H * 0.5f;
        X = ScrollBar->PosX1 - W * 0.5f;
        Y = ((ScrollBar->PosY2 - H * 0.5f) - Y) * Fraction + Y;
        if (W < ScrollBar->MinScaleX)
            W = ScrollBar->MinScaleX;
    }
    else
    {
        if (W < ScrollBar->MinScaleX)
            W = ScrollBar->MinScaleX;
        X = ScrollBar->PosX1 + W * 0.5f;
        X = ((ScrollBar->PosX2 - W * 0.5f) - X) * Fraction + X;
        Y = ScrollBar->PosY1 - H * 0.5f;
        if (H < ScrollBar->MinScaleY)
            H = ScrollBar->MinScaleY;
    }
    FMenuSprite* Sprites[4] = { &ScrollBar->Blurred, &ScrollBar->Focused, &ScrollBar->SelectedBlurred, &ScrollBar->SelectedFocused };
    for (INT i = 0; i < 4; i++)
    {
        Sprites[i]->PosX = X;
        Sprites[i]->PosY = Y;
        Sprites[i]->ScaleX = W;
        Sprites[i]->ScaleY = H;
    }
    UpdatePageUpDownAreas(ScrollBar);
    DispatchCallback(ScrollBar->OnScroll, FName(TEXT("OnScroll"), FNAME_Add), FName(NAME_None), ScrollBar->ContextID);
}

void AMenuBase::LayoutMenuScrollBar(FMenuScrollBar* ScrollBar)
{
    FLOAT Fraction = 0.f;
    if (ScrollBar->DisplayCount < ScrollBar->Length)
        Fraction = (FLOAT)ScrollBar->Position / (FLOAT)(ScrollBar->Length - ScrollBar->DisplayCount);
    LayoutMenuScrollBar(ScrollBar, Fraction);
}

void AMenuBase::LayoutMenuScrollBarEx(FMenuScrollBar* ScrollBar, FMenuActiveWidget* PageUpArea, FMenuActiveWidget* PageDownArea)
{
    ScrollBar->PageUpArea = PageUpArea;
    ScrollBar->PageDownArea = PageDownArea;
    LayoutMenuScrollBar(ScrollBar);
}

void AMenuBase::UpdatePageUpDownAreas(FMenuScrollBar* ScrollBar)
{
    FMenuActiveWidget* Up = ScrollBar->PageUpArea;
    FMenuActiveWidget* Down = ScrollBar->PageDownArea;
    if (!Up && !Down)
        return;
    if (!Up || !Down)
    {
        GLog->Logf(NAME_Warning, TEXT("Only one of PageUpArea & PageDownArea defined!"));
        return;
    }
    const FMenuSprite& Thumb = ScrollBar->Blurred;
    if (ScrollBar->PosX1 == ScrollBar->PosX2)
    {
        Up->ActiveArea.X1 = Thumb.PosX - Thumb.ScaleX * 0.5f;
        Up->ActiveArea.X2 = Thumb.ScaleX * 0.5f + Thumb.PosX;
        Up->ActiveArea.Y1 = ScrollBar->PosY1;
        Up->ActiveArea.Y2 = Thumb.PosY - Thumb.ScaleY * 0.5f;
        Down->ActiveArea.X1 = Thumb.PosX - Thumb.ScaleX * 0.5f;
        Down->ActiveArea.X2 = Thumb.ScaleX * 0.5f + Thumb.PosX;
        Down->ActiveArea.Y1 = Thumb.ScaleY * 0.5f + Thumb.PosY;
        Down->ActiveArea.Y2 = ScrollBar->PosY2;
    }
    else if (ScrollBar->PosY1 == ScrollBar->PosY2)
    {
        Up->ActiveArea.Y1 = Thumb.PosY - Thumb.ScaleY * 0.5f;
        Up->ActiveArea.Y2 = Thumb.ScaleY * 0.5f + Thumb.PosY;
        Up->ActiveArea.X1 = ScrollBar->PosX1;
        Up->ActiveArea.X2 = Thumb.PosX - Thumb.ScaleX * 0.5f;
        Down->ActiveArea.Y1 = Thumb.PosY - Thumb.ScaleY * 0.5f;
        Down->ActiveArea.Y2 = Thumb.ScaleY * 0.5f + Thumb.PosY;
        Down->ActiveArea.X1 = Thumb.ScaleX * 0.5f + Thumb.PosX;
        Down->ActiveArea.X2 = ScrollBar->PosX2;
    }
    else
        GLog->Logf(NAME_Warning, TEXT("Only vertical and horizonatal PageUpArea & PageDownArea supported!"));
    // only the page up area's centre is kept up to date
    Up->ActiveArea.PosX = (Up->ActiveArea.X2 + Up->ActiveArea.X1) * 0.5f;
    Up->ActiveArea.PosY = (Up->ActiveArea.Y2 + Up->ActiveArea.Y1) * 0.5f;
}

// 0x0023bc13
void AMenuBase::execLayoutMenuScrollBar(FFrame& Stack, RESULT_DECL)
{
    P_GET_WIDGET(FMenuScrollBar, ScrollBar);
    P_FINISH;
    LayoutMenuScrollBar(ScrollBar);
}

// 0x0023bc9b
void AMenuBase::execLayoutMenuScrollBarEx(FFrame& Stack, RESULT_DECL)
{
    P_GET_WIDGET(FMenuScrollBar, ScrollBar);
    P_GET_WIDGET(FMenuActiveWidget, PageUpArea);
    P_GET_WIDGET(FMenuActiveWidget, PageDownArea);
    P_FINISH;
    LayoutMenuScrollBarEx(ScrollBar, PageUpArea, PageDownArea);
}

void AMenuBase::PostScriptDestroyed()
{
    for (TFieldIterator<UProperty> It(GetClass()); It; ++It)
    {
        UStructProperty* Prop = Cast<UStructProperty>(*It);
        if (!Prop || !IsMenuClass(Prop, FName(NAME_MenuActor)))
            continue;
        for (INT i = 0; i < Prop->ArrayDim; i++)
        {
            FMenuActor* MenuActor = (FMenuActor*)((BYTE*)this + Prop->Offset + i * Prop->GetElementSize());
            if (MenuActor->Actor)
            {
                XLevel->DestroyActor(MenuActor->Actor, 0);
                MenuActor->Actor = NULL;
            }
        }
    }
}

void AMenuBase::CalcPivotCoords(BYTE DrawPivot, FLOAT& X, FLOAT& Y, FLOAT W, FLOAT H)
{
    switch (DrawPivot)
    {
    case 0: // top left
        break;
    case 1: // top
        X -= W * 0.5f;
        break;
    case 2: // top right
        X -= W;
        break;
    case 3: // right
        X -= W;
        Y -= H * 0.5f;
        break;
    case 4: // bottom right
        X -= W;
        Y -= H;
        break;
    case 5: // bottom
        X -= W * 0.5f;
        Y -= H;
        break;
    case 6: // bottom left
        Y -= H;
        break;
    case 7: // left
        Y -= H * 0.5f;
        break;
    case 8: // centre
        X -= W * 0.5f;
        Y -= H * 0.5f;
        break;
    default:
        GLog->Logf(NAME_Error, TEXT("CalcPivotCoords() -- Unknown DrawPivot"));
    }
}

// 0x00242fc1. loads each listed package and keeps its objects referenced.
void APreCacheGame::execCachePackageList(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    DOUBLE Start = appSeconds();
    for (INT i = 0; i < PackageList.Num(); i++)
    {
        UPackage* Package = Cast<UPackage>(LoadPackage(NULL, *PackageList[i], 2));
        if (!Package)
        {
            GLog->Logf(NAME_Error, TEXT("Couldn't pre-cache %s!"), *PackageList[i]);
            continue;
        }
        for (INT j = 0; j < GObjObjects.Num(); j++)
            if (GObjObjects[j] && GObjObjects[j]->IsIn(Package))
                Cache.AddItem(GObjObjects[j]);
    }
    GLog->Logf(NAME_Log, TEXT("CacheMenuClasses (%f seconds)"), appSeconds() - Start);
}
