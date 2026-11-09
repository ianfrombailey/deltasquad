    FString       ProxyServerHost;   // 0x250
    INT           ProxyServerPort;   // 0x258
    BYTE          HTTPState;         // 0x25c
    sockaddr_in   LocalAddr;         // 0x260
    sockaddr_in   ServerAddr;        // 0x270
    SOCKET        ServerSocket;      // 0x280
    FResolveInfo* ResolveInfo;       // 0x284
    FURL          DownloadURL;       // 0x288
    TArray<BYTE>  ReceivedData;      // 0x2b8
    TArray<FString> Headers;         // 0x2c0
    DOUBLE        ConnectStartTime;  // 0x2c8

    // 0x0022a1d8
    UHTTPDownload();
    // 0x00229f89
    void StaticConstructor();
    // 0x00229ef3
    void Destroy() override;
    // 0x0022a1a0
    void Serialize(FArchive& Ar) override;
    // 0x0022a084, slot 0x78
    UBOOL TrySkipFile() override;
    // 0x0022ae80, slot 0x7c
    void ReceiveFile(UNetConnection* InConnection, INT InPackageIndex, const TCHAR* Params, UBOOL InCompression) override;
    // 0x0022a3d4, slot 0x84
    void Tick() override;
    // 0x0022a0c0. reads what the socket has into ReceivedData.
    UBOOL FetchData();
