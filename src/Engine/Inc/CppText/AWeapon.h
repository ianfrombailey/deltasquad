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
    // 0x0004259e
    void eventDoMeleeAttack()
    {
        static FName NAME_DoMeleeAttack(TEXT("DoMeleeAttack"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_DoMeleeAttack), NULL);
    }
    // 0x00042530
    void eventHolsterAttachment()
    {
        static FName NAME_HolsterAttachment(TEXT("HolsterAttachment"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_HolsterAttachment), NULL);
    }
    // 0x000424c2
    void eventTurretFire()
    {
        static FName NAME_TurretFire(TEXT("TurretFire"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_TurretFire), NULL);
    }
    // 0x00042567
    void eventReleaseGrenade()
    {
        static FName NAME_ReleaseGrenade(TEXT("ReleaseGrenade"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_ReleaseGrenade), NULL);
    }
    // 0x0010888d, slot 0x7c.
    INT* GetOptimizedRepList(BYTE* Recent, void* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel) override;
