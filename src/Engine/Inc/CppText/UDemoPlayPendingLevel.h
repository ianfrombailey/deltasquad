    UDemoPlayPendingLevel() = default;

    // 0x00054a81
    void Tick(FLOAT DeltaTime) override;
    // 0x00052bec
    UNetDriver* GetDriver() override { return DemoRecDriver; }
    // 0x00058eeb
    void SendJoin() override { SentJoin = 1; }
    // never skips a file; shared with UObject's return 0
    UBOOL TrySkipFile() override { return 0; }

    EAcceptConnection NotifyAcceptingConnection() override { return ACCEPTC_Reject; }
    void NotifyAcceptedConnection(UNetConnection* Connection) override {}
    // 0x000c8eb5
    UBOOL NotifyAcceptingChannel(UChannel* Channel) override { return 1; }
    ULevel* NotifyGetLevel() override { return nullptr; }
    // 0x00058064
    void NotifyReceivedText(UNetConnection* Connection, const TCHAR* Text) override;
    // 0x0003edda, same as the pc's: false.
    UBOOL NotifySendingFile(UNetConnection* Connection, FGuid GUID) override { return 0; }
    // 0x000afd8c: nothing
    void NotifyReceivedFile(UNetConnection* Connection, INT PackageIndex, const TCHAR* Error, UBOOL Skipped) override {}
