    // 0x00132b0d
    UBOOL Tick(FLOAT DeltaSeconds, ELevelTick TickType) override;
    // 0x00032743
    UBOOL IsAPlayerController() override { return 1; }
    // 0x00100860. frees the input and cheat objects.
    void PostScriptDestroyed() override;
    // 0x000fdc07. whether a local viewport plays this controller.
    UBOOL LocalPlayerController() override;
    // 0x000fd421. CT's name. only while walking or crouched.
    UBOOL WantsLedgeCheck() override;
    // 0x00070cad. CT's name.
    UBOOL StopAtLedge() override { return 0; }
    // 0x000e54f4. names invented. plays the sound for the local player's viewport.
    void ClientHearSound(AActor* Actor, USound* Sound, const FVector& Location, DWORD Flags);
    // 0x000e903b. CT's name.
    void CheckHearSound(AActor* SoundMaker, USound* Sound, INT Flags) override;
    // 0x00100cd7. CT's name. a player's anchor within reach counts as its occupied node.
    void SetAnchor(ANavigationPoint* NewAnchor) override;
    // 0x0010012f. follows RealViewTarget's pawn or view target and tells the client about a change.
    AActor* GetViewTarget() override;
    // 0x00130679. a controller only matters to itself.
    UBOOL IsNetRelevantFor(APlayerController* RealViewer, AActor* Viewer, const FVector& SrcLocation) override;
    // 0x000fd69d
    void eventClientSetViewTarget(AActor* A)
    {
        static FName NAME_ClientSetViewTarget(TEXT("ClientSetViewTarget"), FNAME_Intrinsic);
        struct { AActor* A; } Parms{A};
        ProcessEvent(FindFunctionChecked(NAME_ClientSetViewTarget), &Parms);
    }
    // 0x00100891. CT's name. turns by the input, adds a weapon's recoil, then the view shake and flash events.
    void UpdateRotation(FLOAT DeltaTime, FLOAT MaxPitch);
    // 0x001216fb
    void eventClientOpenXMenu(const FString& MenuClass, UBOOL bDisconnect, const FString& Msg1, const FString& Msg2)
    {
        static FName NAME_ClientOpenXMenu(TEXT("ClientOpenXMenu"), FNAME_Intrinsic);
        struct { FString MenuClass; UBOOL bDisconnect; FString Msg1; FString Msg2; } Parms{MenuClass, bDisconnect, Msg1, Msg2};
        ProcessEvent(FindFunctionChecked(NAME_ClientOpenXMenu), &Parms);
    }
    // 0x00121600
    void eventShowMenu(const FString& MenuClass, const FString& Title, const FString& Text, const FString& PicName, const FString& Next)
    {
        static FName NAME_ShowMenu(TEXT("ShowMenu"), FNAME_Intrinsic);
        struct { FString MenuClass; FString Title; FString Text; FString PicName; FString Next; } Parms{MenuClass, Title, Text, PicName, Next};
        ProcessEvent(FindFunctionChecked(NAME_ShowMenu), &Parms);
    }
    // 0x00056485
    void eventClientShowSingularMenu(const FString& Menu, const FString& Args)
    {
        static FName NAME_ClientShowSingularMenu(TEXT("ClientShowSingularMenu"), FNAME_Intrinsic);
        struct { FString Menu; FString Args; } Parms{Menu, Args};
        ProcessEvent(FindFunctionChecked(NAME_ClientShowSingularMenu), &Parms);
    }
    // 0x00121689
    void eventSetProgressMessage(INT Index, const FString& S, FColor C)
    {
        static FName NAME_SetProgressMessage(TEXT("SetProgressMessage"), FNAME_Intrinsic);
        struct { INT Index; FString S; FColor C; } Parms{Index, S, C};
        ProcessEvent(FindFunctionChecked(NAME_SetProgressMessage), &Parms);
    }
    // 0x0011db32
    void eventSetProgressTime(FLOAT T)
    {
        static FName NAME_SetProgressTime(TEXT("SetProgressTime"), FNAME_Intrinsic);
        struct { FLOAT T; } Parms{T};
        ProcessEvent(FindFunctionChecked(NAME_SetProgressTime), &Parms);
    }
    // 0x00052f9d
    void eventClientCloseXMenu(UBOOL bCloseAll, UBOOL bCancel)
    {
        static FName NAME_ClientCloseXMenu(TEXT("ClientCloseXMenu"), FNAME_Intrinsic);
        struct { UBOOL bCloseAll; UBOOL bCancel; } Parms{bCloseAll, bCancel};
        ProcessEvent(FindFunctionChecked(NAME_ClientCloseXMenu), &Parms);
    }
    // 0x00103887. name invented. slot 0x22c: draws the queued player names and forgets them.
    virtual void DrawPlayerNames(class FPlayerSceneNode* SceneNode);
    // 0x000563b8
    void eventClientMessage(const FString& S, FName Type)
    {
        static FName NAME_ClientMessage(TEXT("ClientMessage"), FNAME_Intrinsic);
        struct { FString S; FName Type; } Parms{S, Type};
        ProcessEvent(FindFunctionChecked(NAME_ClientMessage), &Parms);
    }
    // 0x00181eb9
    void eventUpdateName(const FString& NewName)
    {
        static FName NAME_UpdateName(TEXT("UpdateName"), FNAME_Intrinsic);
        struct { FString NewName; } Parms{NewName};
        ProcessEvent(FindFunctionChecked(NAME_UpdateName), &Parms);
    }
    // 0x000ea72f
    void eventServerValidationResponse(const FString& Response)
    {
        static FName NAME_ServerValidationResponse(TEXT("ServerValidationResponse"), FNAME_Intrinsic);
        struct { FString Response; } Parms{Response};
        ProcessEvent(FindFunctionChecked(NAME_ServerValidationResponse), &Parms);
    }
    // 0x000fd72d
    void eventViewShake(FLOAT DeltaTime)
    {
        static FName NAME_ViewShake(TEXT("ViewShake"), FNAME_Intrinsic);
        struct { FLOAT DeltaTime; } Parms{DeltaTime};
        ProcessEvent(FindFunctionChecked(NAME_ViewShake), &Parms);
    }
    // 0x000fd6e3
    void eventViewFlash(FLOAT DeltaTime)
    {
        static FName NAME_ViewFlash(TEXT("ViewFlash"), FNAME_Intrinsic);
        struct { FLOAT DeltaTime; } Parms{DeltaTime};
        ProcessEvent(FindFunctionChecked(NAME_ViewFlash), &Parms);
    }
    // 0x000fde0f. CT's name. capped by the server; a slower connection scales the voice chat rate down.
    void SetNetSpeed(INT NewSpeed);
    // 0x0010b06c. CT's name. takes the player from its old controller; a client joins voice chat.
    void SetPlayer(UPlayer* InPlayer);
    // 0x001056fc
    void eventInitInputSystem()
    {
        static FName NAME_InitInputSystem(TEXT("InitInputSystem"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_InitInputSystem), NULL);
    }
    // 0x000def8a
    void eventPreClientTravel()
    {
        static FName NAME_PreClientTravel(TEXT("PreClientTravel"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_PreClientTravel), NULL);
    }
    // 0x00107b02, slot 0x7c.
    INT* GetOptimizedRepList(BYTE* Recent, void* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel) override;
    // 0x000dfe45 (name invented).
    UBOOL CanHearSound(const FVector& ListenerLocation, AActor* Source, FLOAT Radius);
    // 0x000e526f
    void eventClientHearSound(AActor* Actor, USound* Sound, const FVector& SoundLocation, INT Flags);
