    // 0x00153d9e
    void PostEditChange() override;
    void Initialize(INT InMaxParticles) override;
    void CleanUp() override;
    void SpawnParticle(INT Index, FLOAT SpawnTime, INT Flags, INT SpawnFlags, const FVector& LocalLocationOffset, const FMatrix& Rotation) override;
    INT UpdateParticles(FLOAT DeltaTime) override;
    void UpdateParticle(FLOAT DeltaTime, INT Index) override;
    // slot 0x9c.
    virtual INT RenderParticles(struct FActorRenderData* Data, class FLevelSceneNode* SceneNode, TMemLink<class FDynamicLight*>* Lights, class FRenderInterface* RI) override;
