    UFileChannel* Ch;            // 0x250

    // 0x00052d38
    void Serialize(FArchive& Ar) override;
    // 0x00052d59
    void Destroy() override;
    // 0x0005a86d, slot 0x78
    UBOOL TrySkipFile() override;
    // 0x0005a8e2, slot 0x7c
    void ReceiveFile(UNetConnection* InConnection, INT InPackageIndex, const TCHAR* Params, UBOOL InCompression) override;
