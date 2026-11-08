    UPackageMapLevel() : Connection(nullptr) {}
    // 0x00058a77
    explicit UPackageMapLevel(UNetConnection* InConnection) : Connection(InConnection) {}

    UNetConnection* Connection;  // 0x6c
