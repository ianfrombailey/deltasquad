    // 0x0014eb00, slot 0x7c
    void CleanUp() override;
    // 0x0014d409
    void PostEditChange() override;
    void SpawnParticle(INT Index, FLOAT SpawnTime, INT Flags, INT SpawnFlags, const FVector& LocalLocationOffset, const FMatrix& Rotation) override;
    INT UpdateParticles(FLOAT DeltaTime) override;
    void PostLoad() override;
    void Initialize(INT InMaxParticles) override;
    // slot 0x9c.
    virtual INT RenderParticles(struct FActorRenderData* Data, class FLevelSceneNode* SceneNode, TMemLink<class FDynamicLight*>* Lights, class FRenderInterface* RI) override;
    // 0x0014d488, slot 0xa4. width scale at a relative time.
    virtual FLOAT GetWidthScale(FLOAT RelativeTime);
    // 0x0014d428, slot 0xa8. always 1 on the Xbox.
    virtual FLOAT GetPointWidthScale(FLOAT RelativeTime, INT PointIndex);
    // 0x0014d4a5, slot 0xa0.
    virtual void GetNewRibbonPoint(FVector* Location, FVector* Axis, FLOAT* Width);
