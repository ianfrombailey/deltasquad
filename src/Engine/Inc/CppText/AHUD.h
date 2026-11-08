    // 0x000defc1
    UFont* eventLoadFontStatic(INT I)
    {
        static FName NAME_LoadFontStatic(TEXT("LoadFontStatic"), FNAME_Intrinsic);
        struct { INT I; UFont* ReturnValue; } Parms{I, NULL};
        ProcessEvent(FindFunctionChecked(NAME_LoadFontStatic), &Parms);
        return Parms.ReturnValue;
    }
    // 0x000e4b08. one font size larger for each width the canvas is under, from the default ConsoleFontSize.
    UFont* GetConsoleFont(UCanvas* C);
    // 0x000ea460. the loading, saving, connecting or precaching message; true when one is drawn.
    UBOOL DrawLevelAction(UCanvas* C);
