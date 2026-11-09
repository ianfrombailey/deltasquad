    // 0x000c51cf
    void Destroy() override;
    // 0x000c51b8
    void PostLoad() override;
    // 0x000c7c6a
    FString GetDescription() const override;
    // 0x000c5415, slot 0x9c. draws the particles and returns how many; each emitter type draws its own.
    virtual INT RenderParticles(struct FActorRenderData* Data, class FLevelSceneNode* SceneNode, TMemLink<class FDynamicLight*>* Lights, class FRenderInterface* RI);
    // 0x000c51df. CT's name. starts the emitter over with no particles and a new initial delay and reset time.
    virtual void Reset();
    // 0x000c5829
    void PostEditChange() override;
    // 0x000c7b2d, slot 0x78. name invented.
    virtual void Initialize(INT InMaxParticles);
    // 0x000c6eef, slot 0x7c. name invented.
    virtual void CleanUp();
    // 0x000c5247, slot 0x84. name invented.
    virtual void Scale(FLOAT Factor);
    // 0x000c5951, slot 0x8c. name invented.
    virtual FLOAT SpawnParticles(FLOAT OldLeftover, FLOAT Rate, FLOAT DeltaTime);
    // 0x000c6f18, slot 0x90. name invented.
    virtual void SpawnParticle(INT Index, FLOAT SpawnTime, INT Flags, INT SpawnFlags, const FVector& LocalLocationOffset, const FMatrix& Rotation);
    // 0x000c5ac7, slot 0x94. name invented.
    virtual INT UpdateParticles(FLOAT DeltaTime);
    // slot 0x98, empty in this class
    virtual void UpdateParticle(FLOAT DeltaTime, INT Index) {}
    // 0x000c53c0, slot 0x88. CT's name.
    virtual void SetStartLocationRange(FLOAT XMax, FLOAT XMin, FLOAT YMax, FLOAT YMin, FLOAT ZMax, FLOAT ZMin);
