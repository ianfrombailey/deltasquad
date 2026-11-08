    UBOOL ConsoleCommand(const TCHAR* Cmd, FOutputDevice& Ar);
    // 0x000c9e79. the global interactions, then each player's or only Player's, until one takes the key.
    UBOOL MasterProcessKeyType(UPlayer* Player, BYTE iKey, TCHAR Unicode);
    // 0x000c9fcd
    UBOOL MasterProcessKeyEvent(UPlayer* Player, INT iKey, INT State, FLOAT Delta);
    // 0x000ca0e8
    void MasterProcessTick(FLOAT DeltaTime);
    // 0x000ca192. the players' interactions first, then the global ones.
    void MasterProcessPreRender(UCanvas* Canvas);
    // 0x000ca22b
    void MasterProcessPostRender(UCanvas* Canvas);
    // 0x000ca2c4
    void MasterProcessMessage(const FString& Msg, FLOAT MsgLife);

    // 0x000c9ad2
    UBOOL eventProcess_KeyType(const TArray<UInteraction*>& InteractionArray, BYTE& Key, const FString& Unicode)
    {
        static FName NAME_Process_KeyType(TEXT("Process_KeyType"), FNAME_Intrinsic);
        struct { TArray<UInteraction*> InteractionArray; BYTE Key; FString Unicode; UBOOL ReturnValue; } Parms{InteractionArray, Key, Unicode, 0};
        ProcessEvent(FindFunctionChecked(NAME_Process_KeyType), &Parms);
        Key = Parms.Key;
        return Parms.ReturnValue;
    }
    // 0x000c9b71
    UBOOL eventProcess_KeyEvent(const TArray<UInteraction*>& InteractionArray, BYTE& Key, BYTE& Action, FLOAT Delta)
    {
        static FName NAME_Process_KeyEvent(TEXT("Process_KeyEvent"), FNAME_Intrinsic);
        struct { TArray<UInteraction*> InteractionArray; BYTE Key; BYTE Action; FLOAT Delta; UBOOL ReturnValue; } Parms{InteractionArray, Key, Action, Delta, 0};
        ProcessEvent(FindFunctionChecked(NAME_Process_KeyEvent), &Parms);
        Key = Parms.Key;
        Action = Parms.Action;
        return Parms.ReturnValue;
    }
    // 0x000c9c08
    void eventProcess_PreRender(const TArray<UInteraction*>& InteractionArray, UCanvas* Canvas)
    {
        static FName NAME_Process_PreRender(TEXT("Process_PreRender"), FNAME_Intrinsic);
        struct { TArray<UInteraction*> InteractionArray; UCanvas* Canvas; } Parms{InteractionArray, Canvas};
        ProcessEvent(FindFunctionChecked(NAME_Process_PreRender), &Parms);
    }
    // 0x000c9c74
    void eventProcess_PostRender(const TArray<UInteraction*>& InteractionArray, UCanvas* Canvas)
    {
        static FName NAME_Process_PostRender(TEXT("Process_PostRender"), FNAME_Intrinsic);
        struct { TArray<UInteraction*> InteractionArray; UCanvas* Canvas; } Parms{InteractionArray, Canvas};
        ProcessEvent(FindFunctionChecked(NAME_Process_PostRender), &Parms);
    }
    // 0x000c9ce0
    void eventProcess_Tick(const TArray<UInteraction*>& InteractionArray, FLOAT DeltaTime)
    {
        static FName NAME_Process_Tick(TEXT("Process_Tick"), FNAME_Intrinsic);
        struct { TArray<UInteraction*> InteractionArray; FLOAT DeltaTime; } Parms{InteractionArray, DeltaTime};
        ProcessEvent(FindFunctionChecked(NAME_Process_Tick), &Parms);
    }
    // 0x000c9d50
    void eventProcess_Message(const FString& Msg, FLOAT MsgLife, const TArray<UInteraction*>& InteractionArray)
    {
        static FName NAME_Process_Message(TEXT("Process_Message"), FNAME_Intrinsic);
        struct { FString Msg; FLOAT MsgLife; TArray<UInteraction*> InteractionArray; } Parms{Msg, MsgLife, InteractionArray};
        ProcessEvent(FindFunctionChecked(NAME_Process_Message), &Parms);
    }
    // 0x000afaad
    UInteraction* eventAddInteraction(const FString& InteractionName, UPlayer* AttachTo)
    {
        static FName NAME_AddInteraction(TEXT("AddInteraction"), FNAME_Intrinsic);
        struct { FString InteractionName; UPlayer* AttachTo; UInteraction* ReturnValue; } Parms{InteractionName, AttachTo, NULL};
        ProcessEvent(FindFunctionChecked(NAME_AddInteraction), &Parms);
        return Parms.ReturnValue;
    }
