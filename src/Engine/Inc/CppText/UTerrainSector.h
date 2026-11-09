    TArray<FTerrainSectorUnknown28>         Unknown28;
    TArray<FTerrainSectorUnknown30>         Unknown30;
    ATerrainInfo*                           Info;
    FBox                                    BoundingBox;
    // quads across, then the sector's heightmap offset (+0x60 X, +0x64 Y)
    INT                                     Unknown58;
    INT                                     Unknown5C;
    INT                                     Unknown60;
    INT                                     Unknown64;
    // the sector's center and radius
    FVector                                 Location;
    FLOAT                                   Radius;
    TArray<FStaticMeshProjectorRenderInfo*> Projectors;
    // the sector's vertex stream, and its first vertex there
    INT                                     Unknown80;
    _WORD                                   Unknown84;
    FRawIndexBuffer                         Unknown88;
    INT                                     UnknownA0;
    INT                                     UnknownA4;
    INT                                     UnknownA8;
    INT                                     UnknownAC;

    UTerrainSector() {}
    // 0x0006b65d
    UTerrainSector(ATerrainInfo* InInfo, INT InOffsetX, INT InOffsetY, INT InQuadsX, INT InQuadsY);

    // 0x0006f0f1
    void AttachProjector(AProjector* Projector, struct FProjectorRenderInfo* Info, INT MinX, INT MinY, INT MaxX, INT MaxY);
    // 0x000617b4. a point of this sector in the heightmap.
    INT GetGlobalVertex(INT X, INT Y);
    // 0x00067232
    UBOOL IsLayerUniform(INT Layer, BYTE Value);
    // 0x0006732f
    UBOOL IsTriangleVisible(INT Pass, INT X, INT Y, INT Triangle, INT Turned);
    // 0x0006b884
    void GenerateTriangles();
    // 0x00067c32
    void StaticLight(UBOOL bForce);
    void Serialize(FArchive& Ar) override;
    void PostLoad() override;
    void Destroy() override;
