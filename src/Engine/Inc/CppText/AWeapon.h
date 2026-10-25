    // 0x000424f9
    void eventLoadAttachment()
    {
        static FName NAME_LoadAttachment(TEXT("LoadAttachment"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_LoadAttachment), nullptr);
    }
