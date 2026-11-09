    // 0x000e9adc. creates the two movie objects the hud plays through.
    AHUD();
    // 0x000def0b, slot 0x1c. frees the movies the hud plays.
    void Destroy() override;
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

    // 0x0011db7c
    void eventShowUpgradeMenu()
    {
        static FName NAME_ShowUpgradeMenu(TEXT("ShowUpgradeMenu"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_ShowUpgradeMenu), nullptr);
    }

    // 0x001370f9
    void eventWorldSpaceOverlays()
    {
        static FName NAME_WorldSpaceOverlays(TEXT("WorldSpaceOverlays"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_WorldSpaceOverlays), nullptr);
    }

    // 0x00137130
    void eventPostRender(UCanvas* Canvas)
    {
        static FName NAME_PostRender(TEXT("PostRender"), FNAME_Intrinsic);
        struct { UCanvas* Canvas; } Parms{Canvas};
        ProcessEvent(FindFunctionChecked(NAME_PostRender), &Parms);
    }
    // 0x00137176
    void eventPostRenderMenus(UCanvas* Canvas)
    {
        static FName NAME_PostRenderMenus(TEXT("PostRenderMenus"), FNAME_Intrinsic);
        struct { UCanvas* Canvas; } Parms{Canvas};
        ProcessEvent(FindFunctionChecked(NAME_PostRenderMenus), &Parms);
    }
