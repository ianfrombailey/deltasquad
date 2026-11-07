    // 0x001793a9
    UBOOL eventIsInVolume(APawn* P)
    {
        static FName NAME_IsInVolume(TEXT("IsInVolume"), FNAME_Intrinsic);
        struct { APawn* P; UBOOL ReturnValue; } Parms{P, 0};
        ProcessEvent(FindFunctionChecked(NAME_IsInVolume), &Parms);
        return Parms.ReturnValue;
    }
    // 0x001793f7
    UBOOL eventAreFactoriesExhausted()
    {
        static FName NAME_AreFactoriesExhausted(TEXT("AreFactoriesExhausted"), FNAME_Intrinsic);
        struct { UBOOL ReturnValue; } Parms{0};
        ProcessEvent(FindFunctionChecked(NAME_AreFactoriesExhausted), &Parms);
        return Parms.ReturnValue;
    }
