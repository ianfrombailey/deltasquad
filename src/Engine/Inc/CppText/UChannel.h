    UNetConnection* Connection;     // 0x28
    INT             Unknown2C;
    // set once the channel starts to close
    INT             Closing;        // 0x30
    INT             ChIndex;        // 0x34
    INT             OpenedLocally;  // 0x38
    INT             Unknown3C;
    INT             Unknown40;
    INT             Unknown44;
    INT             Unknown48;
    INT             Unknown4C;
    INT             Unknown50;
    void*           Unknown54;
    void*           Unknown58;
    INT             Unknown5C;
    INT             Unknown60;

    // 0x00058bdd, slot 0x84. the channel's state as text.
    virtual FString Describe();
