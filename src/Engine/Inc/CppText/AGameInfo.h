    // 0x001217a9
    void eventInitGame(const FString& Options, FString& Error)
    {
        static FName NAME_InitGame(TEXT("InitGame"), FNAME_Intrinsic);
        struct
        {
            FString Options;
            FString Error;
        } Parms{Options, Error};
        ProcessEvent(FindFunctionChecked(NAME_InitGame), &Parms);
        Error = Parms.Error;
    }
    // 0x00121834
    void eventBroadcast(AActor* Sender, const FString& Msg, FName Type)
    {
        static FName NAME_Broadcast(TEXT("Broadcast"), FNAME_Intrinsic);
        struct
        {
            AActor* Sender;
            FString Msg;
            FName   Type;
        } Parms{Sender, Msg, Type};
        ProcessEvent(FindFunctionChecked(NAME_Broadcast), &Parms);
    }
    // 0x000a5f02
    void eventDetailChange()
    {
        static FName NAME_DetailChange(TEXT("DetailChange"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_DetailChange), nullptr);
    }
    // 0x0012da7b
    APlayerController* eventLogin(const FString& Portal, const FString& Options, FString& Error)
    {
        static FName NAME_Login(TEXT("Login"), FNAME_Intrinsic);
        struct { FString Portal; FString Options; FString Error; APlayerController* ReturnValue; } Parms{Portal, Options, Error, NULL};
        ProcessEvent(FindFunctionChecked(NAME_Login), &Parms);
        Error = Parms.Error;
        return Parms.ReturnValue;
    }
    // 0x0012845b
    void eventPostLogin(APlayerController* NewPlayer)
    {
        static FName NAME_PostLogin(TEXT("PostLogin"), FNAME_Intrinsic);
        struct { APlayerController* NewPlayer; } Parms{NewPlayer};
        ProcessEvent(FindFunctionChecked(NAME_PostLogin), &Parms);
    }
    // 0x001284a1
    void eventAcceptInventory(APawn* PlayerPawn)
    {
        static FName NAME_AcceptInventory(TEXT("AcceptInventory"), FNAME_Intrinsic);
        struct { APawn* PlayerPawn; } Parms{PlayerPawn};
        ProcessEvent(FindFunctionChecked(NAME_AcceptInventory), &Parms);
    }
