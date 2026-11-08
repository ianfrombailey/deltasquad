    // 0x000423b1
    void eventTurnOn()
    {
        static FName NAME_TurnOn(TEXT("TurnOn"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_TurnOn), NULL);
    }
    // 0x00042409
    void eventTurnOff()
    {
        static FName NAME_TurnOff(TEXT("TurnOff"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_TurnOff), NULL);
    }
