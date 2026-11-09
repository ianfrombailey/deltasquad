    // slot 0x1e0, implemented by AMenuBase
    virtual void DrawMenu(UCanvas* Canvas, UBOOL bInFocus) {}
    // 0x0011e29b
    void eventDrawMenu(UCanvas* C, UBOOL HasFocus)
    {
        struct { UCanvas* C; UBOOL HasFocus; } Parms{C, HasFocus};
        ProcessEvent(FindFunctionChecked(FName(NAME_DrawMenu)), &Parms);
    }
