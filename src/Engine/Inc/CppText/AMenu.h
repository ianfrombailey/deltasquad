    // 0x0011e29b
    void eventDrawMenu(UCanvas* C, UBOOL HasFocus)
    {
        struct { UCanvas* C; UBOOL HasFocus; } Parms{C, HasFocus};
        ProcessEvent(FindFunctionChecked(FName(NAME_DrawMenu)), &Parms);
    }
