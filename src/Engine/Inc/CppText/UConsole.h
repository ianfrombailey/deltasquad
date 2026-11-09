    // 0x000ca420. CT's name.
    UBOOL IsMenuBackgroundMusicPlaying(USound* Sound);
    // 0x000ca385. CT's name. played without an actor or a place.
    void StartMenuBackgroundMusic(USound* Sound);
    // 0x000ca3e8. CT's name.
    void StopMenuBackgroundMusic(USound* Sound);

    // 0x0011dcd9
    UBOOL eventShowingMenu()
    {
        static FName NAME_ShowingMenu(TEXT("ShowingMenu"), FNAME_Intrinsic);
        struct { UBOOL ReturnValue; } Parms{0};
        ProcessEvent(FindFunctionChecked(NAME_ShowingMenu), &Parms);
        return Parms.ReturnValue;
    }
    // 0x0011dd1e
    void eventRestartMenuBackgroundMusic(UBOOL bOnlyIfNotPlaying)
    {
        static FName NAME_RestartMenuBackgroundMusic(TEXT("RestartMenuBackgroundMusic"), FNAME_Intrinsic);
        struct { UBOOL bOnlyIfNotPlaying; } Parms{bOnlyIfNotPlaying};
        ProcessEvent(FindFunctionChecked(NAME_RestartMenuBackgroundMusic), &Parms);
    }
    // 0x001219cf
    UBOOL eventShowingMenuClass(const FString& MenuClassName)
    {
        static FName NAME_ShowingMenuClass(TEXT("ShowingMenuClass"), FNAME_Intrinsic);
        struct { FString MenuClassName; UBOOL ReturnValue; } Parms{MenuClassName, 0};
        ProcessEvent(FindFunctionChecked(NAME_ShowingMenuClass), &Parms);
        return Parms.ReturnValue;
    }
    // 0x0011dc21
    void eventMenuClose()
    {
        static FName NAME_MenuClose(TEXT("MenuClose"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_MenuClose), nullptr);
    }
    // 0x00121907
    void eventLoadingStarted(const FString& Menu, const FString& Pic, const FString& Title, const FString& Text, UBOOL ShowHints)
    {
        static FName NAME_LoadingStarted(TEXT("LoadingStarted"), FNAME_Intrinsic);
        struct { FString Menu; FString Pic; FString Title; FString Text; UBOOL ShowHints; } Parms{Menu, Pic, Title, Text, ShowHints};
        ProcessEvent(FindFunctionChecked(NAME_LoadingStarted), &Parms);
    }
    // 0x0011dca2
    void eventLoadingFinished()
    {
        static FName NAME_LoadingFinished(TEXT("LoadingFinished"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_LoadingFinished), nullptr);
    }
    // 0x0011dc58
    void eventUpdateLoadingProgress(FLOAT LoadingRatioCompleted)
    {
        static FName NAME_UpdateLoadingProgress(TEXT("UpdateLoadingProgress"), FNAME_Intrinsic);
        struct { FLOAT LoadingRatioCompleted; } Parms{LoadingRatioCompleted};
        ProcessEvent(FindFunctionChecked(NAME_UpdateLoadingProgress), &Parms);
    }
