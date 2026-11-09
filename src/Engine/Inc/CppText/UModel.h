    // 0x0019bcc6, slot 0x90
    void Illuminate(AActor* Owner, UBOOL bChangedOnly) override;
    UPolys*                      Polys;
    TTransArray<FBspNode>        Nodes;
    TTransArray<FVert>           Verts;
    TTransArray<FVector>         Vectors;
    TTransArray<FVector>         Points;
    TTransArray<FBspSurf>        Surfs;
    TArray<FBox>                 Unknown94;
    // per collision bound: the hull's node indices (bit 30 flips the plane), INDEX_NONE, then its box as 6 floats
    TArray<INT>                  LeafHulls;
    TArray<FModelUnknownA4>      UnknownA4;
    TArray<UObject*>             UnknownAC;
    TArray<FBspSection>          Sections;
    TArray<FLightMapTexture>     LightMapTextures;
    TArray<FLightMap>            LightMaps;
    // never serialized
    TArray<INT>                  UnknownCC;
    // whether the space outside the root node is solid
    INT                          RootOutside;
    INT                          UnknownD8;
    INT                          UnknownDC;
    INT                          UnknownE0;
    INT                          NumZones;
    FZoneProperties              Zones[64];

    void Serialize(FArchive& Ar) override;
    UModel();
    void PostLoad() override;
    void EmptyModel(INT EmptySurfInfo, INT EmptyPolys);
    void BuildBound();
    void Destroy() override;

    // 0x000ae025. the render device's copies are only flushed when one is given.
    void ClearRenderData(URenderDevice* RenDev);
    // 0x000ae0bd. groups the nodes into sections by material, poly flags and light map texture and builds their vertices.
    void BuildRenderData();
    // 0x0017b9a0
    FBox GetCollisionBoundingBox(const AActor* Owner) const override;
    // 0x00041fba
    FBox GetRenderBoundingBox(const AActor* Owner) override { return BoundingBox; }
    // 0x0017e441
    UBOOL PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags) override;
    // 0x00181389
    UBOOL LineCheck(FCheckResult& Result, AActor* Owner, const FVector& End, const FVector& Start, const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags) override;
    // 0x0017b8d8. the leaf and zone holding the location; Zone when the zone has no actor.
    FPointRegion PointRegion(AZoneInfo* Zone, const FVector& Location) const;
    // 0x000ac5b4. the leaves a box touches.
    void BoxLeaves(const FBox& Box, TArray<INT>& OutLeaves);
    // 0x001819b7
    void ConvexVolumeNodes(INT iNode, const FVector& Center, const FVector& Extent, const FVector& Normal, TArray<INT>& Result);
    // 0x00181b3c
    INT ConvexVolumeMultiCheck(const FBox& Box, const FPlane* Planes, INT NumPlanes, const FVector& Normal, TArray<INT>& Result);
    // 0x000ad53f
    void AttachProjector(INT iNode, struct FProjectorRenderInfo* Info, const FPlane* Planes);
    // 0x000ab8a2. frees the unused space of the model's arrays.
    void ShrinkModel();
    // 0x0017af88. CT's name. whether the line from Start to End stays in open space; with no nodes, RootOutside.
    UBOOL FastLineCheck(const FVector& End, const FVector& Start);
    // 0x000955c3. half the collision box.
    FVector GetEncroachExtent(AActor* Owner) override { return GetCollisionBoundingBox(Owner).GetExtent(); }
    // 0x00076cc4. the collision box's centre.
    FVector GetEncroachCenter(AActor* Owner) override { return GetCollisionBoundingBox(Owner).GetCenter(); }
    // 0x00070cb0
    UBOOL UseCylinderCollision(const AActor* Owner) override { return 0; }
    // 0x000ab858
    void Rename(const TCHAR* NewName = nullptr, UObject* NewOuter = nullptr) override;
