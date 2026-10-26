    // 0x00046d03
    void Notify(UMeshInstance* Instance, AActor* Owner) override;
    // 0x000425d5
    void eventNotifyScript(AActor* Owner)
    {
        static FName NAME_NotifyScript(TEXT("NotifyScript"), FNAME_Intrinsic);
        struct { AActor* Owner; } Parms{Owner};
        ProcessEvent(FindFunctionChecked(NAME_NotifyScript), &Parms);
    }
