    // 0x00034bae
    FString LowLevelGetRemoteAddress() override { return FString(TEXT("")); }
    // 0x00053d64
    FString LowLevelDescribe() override { return FString(TEXT("Demo recording driver connection")); }

    UDemoRecConnection() {}
    // 0x0005b761
    UDemoRecConnection(UNetDriver* InDriver, const FURL& InURL);
    // 0x00052bf1, slot 0x8c. records the packet when this side is writing the demo.
    void LowLevelSend(void* Data, INT Count) override;
    // 0x000582c9
    void FlushNet() override;
    // 0x00054ab3
    void HandleClientPlayer(APlayerController* PC) override;
