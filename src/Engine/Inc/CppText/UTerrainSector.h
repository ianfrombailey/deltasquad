    TArray<FTerrainSectorUnknown28>         Unknown28;
    TArray<FTerrainSectorUnknown30>         Unknown30;
    ATerrainInfo*                           Info;
    FBox                                    BoundingBox;
    // quads across, then the sector's heightmap offset (+0x60 X, +0x64 Y)
    INT                                     Unknown58;
    INT                                     Unknown5C;
    INT                                     Unknown60;
    INT                                     Unknown64;
    TArray<FStaticMeshProjectorRenderInfo*> Projectors;
    // the sector's vertex stream, and its first vertex there
    INT                                     Unknown80;
    _WORD                                   Unknown84;
    FRawIndexBuffer                         Unknown88;
    INT                                     UnknownA0;
    INT                                     UnknownA4;
    INT                                     UnknownA8;
    INT                                     UnknownAC;

    void Serialize(FArchive& Ar) override;
    void PostLoad() override;
