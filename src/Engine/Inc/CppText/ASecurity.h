    // 0x000fabbe
    void eventServerCallback(INT SecType, const FString& Data)
    {
        static FName NAME_ServerCallback(TEXT("ServerCallback"), FNAME_Intrinsic);
        struct { INT SecType; FString Data; } Parms{SecType, Data};
        ProcessEvent(FindFunctionChecked(NAME_ServerCallback), &Parms);
    }
