    FString  DemoFilename;       // 0x94
    FString  SpectatorClass;     // 0x9c
    FArchive* FileAr;            // 0xa4
    INT      NoFrameCap;         // 0xa8, the url's timedemo option
    INT      Unknown_AC;
    INT      bLoop;              // 0xb0, the url's loop option
    DOUBLE   PlaybackStartTime;  // 0xb4
    DOUBLE   LastRealTime;       // 0xbc
    INT      FrameNum;           // 0xc4
    INT      PlaybackStartFrame; // 0xc8
    FLOAT    ServerDeltaTime;    // 0xcc
    FURL     DemoURL;            // 0xd0
    DOUBLE   LastDemoFrameTime;  // 0x100
    FLOAT    Accumulator;        // 0x108

    // 0x00053d7b. true when this tick should run. while playing it reads the next frame's time from the file.
    UBOOL UpdateDemoTime(FLOAT* DeltaTime);

    // 0x000532ad
    void StaticConstructor();
    // 0x00052c51
    void LowLevelDestroy() override;
    // 0x00034bae
    FString LowLevelGetNetworkNumber() override { return FString(TEXT("")); }

    // 0x00055b53
    UBOOL InitBase(UBOOL bConnect, FNetworkNotify* InNotify, FURL& URL, FString& Error);
    // 0x0005b79f
    UBOOL InitConnect(FNetworkNotify* InNotify, FURL& ConnectURL, FString& Error) override;
    // 0x0005b8c1
    UBOOL InitListen(FNetworkNotify* InNotify, FURL& ListenURL, FString& Error) override;
    // 0x0005bbf0
    void TickDispatch(FLOAT DeltaTime) override;
    // 0x00032743
    UBOOL IsDemoDriver() override { return 1; }
    // 0x00054ac9. the viewer that exists only in the recorded demo.
    void SpawnDemoRecSpectator(UNetConnection* Connection);
