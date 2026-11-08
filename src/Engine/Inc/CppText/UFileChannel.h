    UDownload* Download;        // 0x64
    INT        Unknown68;
    TCHAR      SrcFilename[256];   // 0x6c
    INT        PackageIndex;    // 0x16c
    INT        SentData;        // 0x170

    // 0x00058df6
    FString Describe() override;
