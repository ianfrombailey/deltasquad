    // 0x002317df. closes both sockets without clearing them.
    void PostScriptDestroyed() override;
    // 0x002328e9
    UBOOL Tick(FLOAT DeltaTime, ELevelTick TickType) override;
    // 0x00231d5c. 1 when a send hit an error.
    UBOOL FlushSendBuffer();
    // 0x00231b58
    void CheckConnectionQueue();
    // 0x002318d3
    void CheckConnectionAttempt();
    // 0x002319ae
    void ShutdownConnection();
    // 0x00232722
    void PollConnections();
