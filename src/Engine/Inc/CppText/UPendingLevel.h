    // a level being connected to. the base constructor is 0x00058fc6.
    UPendingLevel() = default;
    // 0x00058771
    UPendingLevel(UEngine* InEngine, const FURL& InURL);

    // slot 0x78
    virtual void Tick(FLOAT DeltaTime) = 0;
    // slot 0x7c
    virtual UNetDriver* GetDriver() = 0;
    // slot 0x80. tells the server to spawn our player.
    virtual void SendJoin() = 0;
    // slot 0x84
    virtual UBOOL TrySkipFile() = 0;

    INT     Success = 0;      // 0x78
    INT     SentJoin = 0;     // 0x7c
    INT     LonePlayer = 0;   // 0x80
    // the connection was opened for a map file request
    INT     Unknown84 = 0;
    INT     FilesNeeded = 0;  // 0x88
    FString Error;            // 0x8c
    FString GameType;         // 0x94
