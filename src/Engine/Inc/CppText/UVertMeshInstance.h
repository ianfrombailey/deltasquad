    TArray<FVector> CachedVerts;
    TArray<FVector> CachedNormals;
    INT             Unknown8C;
    FName           Unknown90;
    INT             CachedLOD;
    UVertMesh*      CachedMesh;
    FLOAT           Unknown9C;
    INT             UnknownA0;

    // 0x00039361
    void Serialize(FArchive& Ar) override;
    // 0x00038ef7. anything but a vert mesh clears the mesh.
    void SetMesh(UMesh* InMesh) override;
    // 0x00038f58
    FBox GetRenderBoundingBox(const AActor* Owner) override;
    // 0x0003815f
    FSphere GetRenderBoundingSphere(const AActor* Owner) override;
    // 0x0003a111
    void Render(FActorRenderData* Data, FLevelSceneNode* SceneNode, TMemLink<FDynamicLight*>* Lights, TMemLink<FProjectorRenderInfo*>* Projectors, FRenderInterface* RI) override;
    // 0x0003a03a. there is only ever one channel.
    FAnimChannel* GetChannel(const FPlayAnim& Anim) override;
    // 0x00039b6d
    void MeshBuildBounds() override;
    // 0x00039508
    void GetFrame(AActor* Owner, FLevelSceneNode* SceneNode, FVector* Verts, INT Size, INT& LODRequest, DWORD TaskFlag);
    // 0x000393e3. the frame's model vertices in world space.
    void GetMeshVerts(AActor* Owner, FVector* Verts, INT Size, INT& Count);
    // 0x00038455
    void SetScale(const FVector& NewScale);
