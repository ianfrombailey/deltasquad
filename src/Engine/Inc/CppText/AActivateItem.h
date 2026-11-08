    // 0x00105694
    FLOAT DurationMultiplier();
    // 0x000cba3c
    FLOAT eventDefaultDuration()
    {
        static FName NAME_DefaultDuration(TEXT("DefaultDuration"), FNAME_Intrinsic);
        struct { FLOAT ReturnValue; } Parms{0.f};
        ProcessEvent(FindFunctionChecked(NAME_DefaultDuration), &Parms);
        return Parms.ReturnValue;
    }
