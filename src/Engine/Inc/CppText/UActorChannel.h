    // what one replicated property element last did, for telling old values apart
    struct FPropertyRetirement
    {
        INT  InPacketId;
        INT  OutPacketId;
        BYTE bReliable;
    };

    ULevel* Level;       // 0x64
    AActor* Actor;       // 0x68
    UClass* ActorClass;  // 0x6c
    DOUBLE  RelevantTime; // 0x70
    DOUBLE  Unknown78;   // Time minus the driver's spawn priority
    DOUBLE  Unknown80;
    INT     Unknown88;
    INT     Unknown8C;   // set by ReceivedNak
    INT     Unknown90;
    INT     Unknown94;
    TArray<BYTE> Recent;  // 0x98
    TArray<BYTE> RepEval; // 0xa0
    TArray<INT>  UnknownA8;
    TArray<FPropertyRetirement> Retirement; // 0xb0

    // 0x00052a13
    void Init(UNetConnection* InConnection, INT InChIndex, UBOOL InOpenedLocally) override;
    // 0x00054ee4
    void SetClosingFlag() override;
    // 0x0005b471
    void Close() override;
    // 0x00056994
    void ReceivedBunch(class FInBunch& Bunch) override;
    // 0x00054f9a
    void ReceivedNak(INT NakPacketId) override;
    // 0x0005489c
    void Serialize(FArchive& Ar) override;
    // 0x00054f07
    void Destroy() override;
    // 0x00056792
    void SetChannelActor(AActor* InActor);
    // 0x0005939b
    void ReplicateActor();

    // 0x00058cce
    FString Describe() override;

    // 0x00053a3e
    void StaticConstructor();
