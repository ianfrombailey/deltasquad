    // 0x000ca701
    void eventInitialized()
    {
        static FName NAME_Initialized(TEXT("Initialized"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_Initialized), NULL);
    }
