    UNetConnection* Connection;     // 0x28
    INT             OpenAcked;      // 0x2c
    // set once the channel starts to close
    INT             Closing;        // 0x30
    INT             ChIndex;        // 0x34
    INT             OpenedLocally;  // 0x38
    INT             OpenPacketId;   // 0x3c
    INT             OpenTemporary;  // 0x40
    INT             ChType;         // 0x44
    INT             NumInRec;       // 0x48
    INT             NumOutRec;      // 0x4c
    INT             Unknown50;
    class FInBunch*  InRec;         // 0x54
    class FOutBunch* OutRec;        // 0x58
    INT             Unknown5C;
    INT             Unknown60;

    // 0x00058bdd, slot 0x84. the channel's state as text.
    virtual FString Describe();

    // 0x000529d8. the channel type's class is registered.
    static UBOOL IsKnownChannelType(INT Type);

    // 0x00054e68. frees the bunch queues and leaves the connection's channel lists.
    void Destroy() override;

    // slot 0x78
    virtual void Init(UNetConnection* InConnection, INT InChIndex, UBOOL InOpenedLocally);
    // slot 0x7c
    virtual void SetClosingFlag();
    // 0x0005b42b, slot 0x80
    virtual void Close();
    // slot 0x88
    virtual void ReceivedBunch(class FInBunch& Bunch);
    // slot 0x8c
    virtual void ReceivedNak(INT NakPacketId);
    // slot 0x90
    virtual void Tick();

    // 0x00059033
    void ReceivedRawBunch(class FInBunch& Bunch);
    // 0x00059134
    INT SendBunch(class FOutBunch* Bunch, UBOOL Merge);
    // 0x000529c2
    UBOOL IsNetReady(UBOOL Saturate);
    // 0x00053147. the payload bytes one more bunch can hold.
    INT MaxSendBytes();
    // 0x0005285a. true when the bunch closed the channel.
    UBOOL ReceivedSequencedBunch(class FInBunch& Bunch);
    // 0x000527ea
    void ReceivedAcks();

    static UClass* ChannelClasses[8];   // 0x0045fd68
    // 0x00052849. walks the queue, checks nothing in this build.
    void AssertInSequenced();
