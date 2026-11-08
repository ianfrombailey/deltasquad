    // 0x000ca701
    void eventInitialized()
    {
        static FName NAME_Initialized(TEXT("Initialized"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_Initialized), NULL);
    }

    // native handlers for interactions with bNativeEvents; xbox slots 0x78 to 0x8c
    // 0x000caca6
    virtual void NativeMessage(FString Msg, FLOAT MsgLife) {}
    virtual UBOOL NativeKeyType(BYTE& iKey, TCHAR Unicode) { return 0; }
    virtual UBOOL NativeKeyEvent(BYTE& iKey, BYTE& State, FLOAT Delta) { return 0; }
    virtual void NativeTick(FLOAT DeltaTime) {}
    virtual void NativePreRender(UCanvas* Canvas) {}
    virtual void NativePostRender(UCanvas* Canvas) {}
