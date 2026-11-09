    FString          Unknown28;
    TArray<FString>  Unknown30;
    INT              Unknown38;
    INT              Unknown3C;

    // 0x000af043
    void Serialize(FArchive& Ar) override;
    // 0x000aeffa. CT's name.
    virtual UBOOL VerifyID(FString ID);
