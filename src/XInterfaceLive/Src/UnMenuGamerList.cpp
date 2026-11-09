// the gamer and friends list menu natives
#include "XInterfaceLiveClasses.h"
#include <stdlib.h>

namespace
{
    // 0x00178a6e. sorts by gamertag, ascending.
    int CompareGamers(const void* Left, const void* Right)
    {
        return appStricmp(*static_cast<const FGamer*>(Left)->Gamertag, *static_cast<const FGamer*>(Right)->Gamertag) > 0 ? 1 : -1;
    }

    // true when the object's class, or a parent, has the name
    UBOOL IsNamedClass(UObject* Object, FName Name)
    {
        for (UClass* Class = Object->GetClass(); Class; Class = Class->GetSuperClass())
            if (Class->GetFName() == Name)
                return 1;
        return 0;
    }

    // 0x001788a2
    INT eventCurrentGamerIsValid(AMenuGamerList* Menu)
    {
        INT Result = 0;
        Menu->ProcessEvent(Menu->FindFunctionChecked(FName(TEXT("CurrentGamerIsValid"), FNAME_Intrinsic)), &Result);
        return Result;
    }

    // 0x0017895f
    void eventFocusOnGamer(AMenuGamerList* Menu, INT Index)
    {
        Menu->ProcessEvent(Menu->FindFunctionChecked(FName(TEXT("FocusOnGamer"), FNAME_Intrinsic)), &Index);
    }

    // 0x00178900
    void eventUpdateInfoText(AMenuGamerList* Menu, INT Index)
    {
        Menu->ProcessEvent(Menu->FindFunctionChecked(FName(TEXT("UpdateInfoText"), FNAME_Intrinsic)), &Index);
    }

    // 0x00178c07
    void SetListPosition(AMenuGamerList* Menu, INT NewPosition)
    {
        if (Menu->GamerListColumns[1].Position == NewPosition)
            return;
        for (INT Column = 0; Column < 3; Column++)
        {
            Menu->GamerListColumns[Column].Position = NewPosition;
            Menu->LayoutMenuStringList(&Menu->GamerListColumns[Column]);
        }
        TArray<FMenuButtonText>& Names = Menu->GamerListColumns[0].Items;
        TArray<FMenuButtonText>& Voices = Menu->GamerListColumns[1].Items;
        TArray<FMenuButtonText>& States = Menu->GamerListColumns[2].Items;
        for (INT i = NewPosition; i < Menu->GamerListColumns[0].DisplayCount + NewPosition; i++)
        {
            if (i >= Menu->Gamers.Num())
                return;
            const FGamer& Gamer = Menu->Gamers[i];
            if (!Gamer.bOnline)
                Names[i].Blurred.DrawColor = Menu->OfflineColor;

            UMaterial* VoiceIcon = nullptr;
            if (Gamer.bIsMuted)
                VoiceIcon = Menu->IconCommunicatorMuted;
            else if (Gamer.bOnline)
            {
                if (Gamer.bIsTalking)
                    VoiceIcon = Menu->IconCommunicatorTalking;
                else if (Gamer.bHasVoice)
                    VoiceIcon = Menu->IconCommunicatorOn;
            }
            FMenuButtonText& Voice = Voices[i];
            Voice.Blurred.Text = TEXT("");
            Voice.BackgroundBlurred.bHidden = 0;
            Voice.BackgroundBlurred.WidgetTexture = VoiceIcon;
            Voice.BackgroundBlurred.TextureCoords.X2 = 0;
            Voice.BackgroundBlurred.TextureCoords.Y2 = 0;
            if (!Gamer.bOnline)
                Voice.BackgroundBlurred.DrawColor = Menu->OfflineColor;
            else if (Gamer.bIsTalking || IsNamedClass(Menu, FName(TEXT("MenuFriendList"), FNAME_Add)))
                Voice.BackgroundBlurred.DrawColor = Voice.Blurred.DrawColor;
            else
                Voice.BackgroundBlurred.DrawColor = Menu->OfflineColor;
            Voice.bDisabled = 1;

            UMaterial* StateIcon = nullptr;
            if (Gamer.bReceivedInvite)
                StateIcon = Menu->IconGameInviteReceived;
            else if (Gamer.bReceivedRequest)
                StateIcon = Menu->IconFriendInviteReceived;
            else if (Gamer.bSentInvite && !Gamer.bInviteAccepted && !Gamer.bInviteRejected)
                StateIcon = Menu->IconGameInviteSent;
            else if (Gamer.bSentRequest)
                StateIcon = Menu->IconFriendInviteSent;
            else if (Gamer.bIsFriend)
                StateIcon = Menu->IconFriendOnline;
            FMenuButtonText& State = States[i];
            State.Blurred.Text = TEXT("");
            State.BackgroundBlurred.bHidden = 0;
            State.BackgroundBlurred.WidgetTexture = StateIcon;
            State.BackgroundBlurred.TextureCoords.X2 = 0;
            State.BackgroundBlurred.TextureCoords.Y2 = 0;
            State.BackgroundBlurred.DrawColor = Gamer.bOnline ? State.Blurred.DrawColor : Menu->OfflineColor;
            State.bDisabled = 1;
        }
    }

    // 0x00178f2f
    void RefreshColumns(AMenuGamerList* Menu)
    {
        Menu->FocusOnNothing();
        const INT NumGamers = Menu->Gamers.Num();
        for (INT Column = 0; Column < 3; Column++)
        {
            TArray<FMenuButtonText>& Items = Menu->GamerListColumns[Column].Items;
            Items.Empty();
            Items.AddZeroed(NumGamers);
        }
        for (INT i = 0; i < NumGamers; i++)
        {
            Menu->GamerListColumns[0].Items[i].ContextID = i;
            Menu->GamerListColumns[0].Items[i].Blurred.Text = Menu->Gamers[i].Gamertag;
            Menu->GamerListColumns[1].Items[i].Blurred.Text = TEXT("");
            Menu->GamerListColumns[2].Items[i].Blurred.Text = TEXT("");
        }
        for (INT Column = 0; Column < 3; Column++)
        {
            Menu->GamerListColumns[Column].DisplayCount = 7;
            Menu->LayoutMenuStringList(&Menu->GamerListColumns[Column]);
            Menu->GamerListColumns[Column].Position = -1;
        }
        SetListPosition(Menu, 0);
        Menu->GamerListScrollBar.Position = Menu->GamerListColumns[0].Position;
        Menu->GamerListScrollBar.Length = NumGamers;
        Menu->GamerListScrollBar.DisplayCount = 7;
        Menu->LayoutMenuScrollBarEx(&Menu->GamerListScrollBar, &Menu->GamerListPageUp, &Menu->GamerListPageDown);
        if (eventCurrentGamerIsValid(Menu))
        {
            eventFocusOnGamer(Menu, Menu->CurrentGamer);
            eventUpdateInfoText(Menu, Menu->CurrentGamer);
        }
        else if (NumGamers > 0)
        {
            eventFocusOnGamer(Menu, 0);
            eventUpdateInfoText(Menu, 0);
        }
    }
}

// 0x00240c94
void AMenuGamerList::execSortGamerList(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
}

// 0x00178bda
void AMenuGamerList::execSortGamerListByGamerTag(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    // 0x00178a8b
    if (Gamers.Num() > 0)
        qsort(&Gamers[0], Gamers.Num(), sizeof(FGamer), CompareGamers);
}

// 0x00178a3b
void AMenuGamerList::execFindFocus(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    // 0x001789be
    INT Found = -1;
    for (INT i = 0; i < GamerListColumns[0].Items.Num(); i++)
    {
        if (GamerListColumns[0].Items[i].bHasFocus)
        {
            CurrentChosen = i;
            Found = i;
            break;
        }
    }
    *static_cast<INT*>(Result) = Found;
}

// 0x001790f9
void AMenuGamerList::execRefreshColumns(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    RefreshColumns(this);
}

// 0x00178eb7
void AMenuGamerList::execSetListPosition(FFrame& Stack, RESULT_DECL)
{
    P_GET_INT(Position);
    P_FINISH;
    SetListPosition(this, Position);
}
