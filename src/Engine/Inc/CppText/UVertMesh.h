    TArray<DWORD>           Unknown128;
    // packed normals, ModelVerts per frame (10 bits per axis, offset by 512)
    TArray<DWORD>           Normals;
    TArray<INT>             Unknown138;
    TArray<FMeshAnimSeq>    AnimSeqs;
    TArray<FBox>            BoundingBoxes;
    TArray<FSphere>         BoundingSpheres;
    INT                     FrameVerts;
    INT                     AnimFrames;
    // one vertex per wedge; positions and normals are rewritten by GetFrame
    FRigidVertexStream      VertexStream;
    // kept only in memory. the first entry's RigidParts are the draw sections.
    FSkeletalMeshUnknown1F0 Unknown184[4];

    // 0x000383f5
    void PostLoad() override;
    // 0x0003ab84
    void Serialize(FArchive& Ar) override;
    // 0x0003813a
    FBox GetRenderBoundingBox(const AActor* Owner) override;
    // 0x00041f95
    FSphere GetRenderBoundingSphere(const AActor* Owner) override;
    // 0x0003aab2
    UClass* MeshGetInstanceClass() override;
    // 0x00038f1a. bRandom is ignored here.
    const FMeshAnimSeq* GetAnimNamed(FName Name, UBOOL bRandom) override;
    // 0x00038438
    INT NumAnimSeqs() override { return AnimSeqs.Num(); }
    // 0x00038445
    const FMeshAnimSeq* GetAnimSeq(INT Index) override { return &AnimSeqs[Index]; }
    // 0x00039db4. builds the vertex stream and the draw sections once.
    UBOOL RenderPreProcess();
