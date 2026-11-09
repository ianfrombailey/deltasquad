    UDownload* Download;        // 0x64
    FArchive*  SendFileAr;      // 0x68
    TCHAR      SrcFilename[256];   // 0x6c
    INT        PackageIndex;    // 0x16c
    INT        SentData;        // 0x170

    // 0x00059df0
    void ReceivedBunch(class FInBunch& Bunch) override;
    // 0x0005a096
    void Tick() override;
    // 0x00058df6
    FString Describe() override;
    // 0x00054ffc
    void Destroy() override;

    // 0x00053a59
    void StaticConstructor();
