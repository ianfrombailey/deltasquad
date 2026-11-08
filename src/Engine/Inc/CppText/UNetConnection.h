    // members are added as their code is decompiled
    UPackageMap* PackageMap;    // 0x98
    FString CDKeyResponse;      // 0xc8, the client's answer to the cd key challenge

    // the other side's address as text; xbox slot 0x80
    virtual FString LowLevelGetRemoteAddress() = 0;
