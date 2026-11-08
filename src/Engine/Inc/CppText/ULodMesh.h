    // 8 when saved by this engine
    INT                  LodMeshVersion;
    INT                  Unknown5C;
    TArray<INT>          Unknown60;
    TArray<UMaterial*>   Materials;
    FVector              Scale;
    // the mesh's origin and rotation in the coordinates it was imported in
    FVector              Origin;
    FRotator             RotOrigin;
    TArray<_WORD>        Unknown94;
    TArray<FMeshFace>    Faces;
    TArray<_WORD>        UnknownA4;
    TArray<FMeshWedge>   Wedges;
    TArray<FMeshMaterial> MeshMaterials;
    INT                  UnknownBC;
    INT                  UnknownC0;
    INT                  UnknownC4;
    INT                  UnknownC8;
    INT                  UnknownCC;
    INT                  UnknownD0;
    FLOAT                  UnknownD4;
    FLOAT                  UnknownD8;
    FLOAT                  UnknownDC;
    FLOAT                  UnknownE0;
    INT                  UnknownE4;
    FLodMeshUnknownE8    UnknownE8;
    INT                  Unknown120;

    void Serialize(FArchive& Ar) override;
    // 0x00038dca
    UClass* MeshGetInstanceClass() override;
