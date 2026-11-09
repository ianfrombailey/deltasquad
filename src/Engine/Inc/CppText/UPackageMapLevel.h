    UPackageMapLevel() : Connection(nullptr) {}
    // 0x00058a77
    explicit UPackageMapLevel(UNetConnection* InConnection) : Connection(InConnection) {}

    // 0x000541b6
    UBOOL CanSerializeObject(UObject* Obj) override;
    // 0x00054203
    UBOOL SerializeObject(FArchive& Ar, UClass* Class, UObject*& Obj) override;

    UNetConnection* Connection;  // 0x6c
