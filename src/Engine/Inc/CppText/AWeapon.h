    // 0x00206f36 (a CTGame copy)
    void eventServerStopFire()
    {
        static FName NAME_ServerStopFire(TEXT("ServerStopFire"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_ServerStopFire), nullptr);
    }
    // 0x00206f6d (a CTGame copy)
    void eventForceReload()
    {
        static FName NAME_ForceReload(TEXT("ForceReload"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_ForceReload), nullptr);
    }
    // 0x000424f9
    void eventLoadAttachment()
    {
        static FName NAME_LoadAttachment(TEXT("LoadAttachment"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_LoadAttachment), nullptr);
    }
