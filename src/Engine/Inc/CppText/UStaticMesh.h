    TArray<FStaticMeshSection>           Sections;
    FStaticMeshVertexStream              VertexStream;
    FStaticMeshColorStream               ColorStream;
    FStaticMeshColorStream               AlphaStream;
    TArray<FStaticMeshUVStream>          UVStreams;
    FStaticMeshTangentStream             TangentStream;
    FRawIndexBuffer                      IndexBuffer;
    FRawIndexBuffer                      WireframeIndexBuffer;
    TArray<FStaticMeshMaterial>          Materials;
    TArray<FStaticMeshCollisionTriangle> CollisionTriangles;
    TArray<FStaticMeshCollisionNode>     CollisionNodes;
    // multiplies the collision nodes' bounds (name invented)
    FVector                              CollisionScale;
    UModel*                              CollisionModel;
    // counts sphere queries; a collision triangle keeps the count of the last query that found it
    INT                                  Unknown148;
    UBOOL                                UseSimpleLineCollision;
    UBOOL                                UseSimpleBoxCollision;
    UBOOL                                UseVertexColor;
    UBOOL                                UseSimpleKarmaCollision;
    UBOOL                                UseCollisionForBakedShadowsOnly;
    UBOOL                                LoadVertexColorInGame;
    UBOOL                                AlwaysBuildBumpData;
    BYTE                                 ShaderUsage;
    TLazyArray<FStaticMeshTriangle>      RawTriangles;
    // 9 when saved by this engine, -1 for packages before version 81
    INT                                  InternalVersion;
    INT                                  Unknown184;
    // object references from older package versions
    UObject*                             Unknown188;
    UObject*                             Unknown18C;
    UObject*                             Unknown190;
    // the karma shapes of the mesh, then the geometry made from them for each scale it is used at (names invented)
    UKMeshProps*                         KarmaProps;
    TArray<McdGeometry*>                 KarmaGeometries;
    TArray<FVector>                      KarmaScales;
    BYTE                                 TypeOfMaterial;

    void StaticConstructor();
    void Serialize(FArchive& Ar) override;
    // 0x000987d9
    void PostLoad() override;
    void PostEditChange() override;
    void Destroy() override;
    void Rename(const TCHAR* NewName, UObject* NewOuter) override;
    // 0x001937f7
    FBox GetCollisionBoundingBox(const AActor* Owner) const override;
    // 0x00041fba
    FBox GetRenderBoundingBox(const AActor* Owner) override { return BoundingBox; }
    // 0x00095059
    FSphere GetRenderBoundingSphere(const AActor* Owner) override { return BoundingSphere; }
    // 0x00192700
    UBOOL UseCylinderCollision(const AActor* Owner) override { return Owner->bUseCylinderCollision; }
    // 0x001960bf
    UBOOL PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags) override;
    // 0x00195caf
    UBOOL LineCheck(FCheckResult& Result, AActor* Owner, const FVector& End, const FVector& Start, const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags) override;
    // 0x000955c3. half the collision box.
    FVector GetEncroachExtent(AActor* Owner) override { return GetCollisionBoundingBox(Owner).GetExtent(); }
    // 0x00076cc4. the collision box's centre.
    FVector GetEncroachCenter(AActor* Owner) override { return GetCollisionBoundingBox(Owner).GetCenter(); }
    // 0x0019621f. name invented. adds the collision triangles that may touch the world space sphere, each once.
    void SphereQuery(AActor* Owner, const FSphere& Sphere, TArray<FStaticMeshCollisionTriangle*>& Triangles);
    // 0x00097bb9, slot 0x9c. works out ShaderUsage from the owner's skins.
    void UpdateShaderUsage(AActor* Owner);
