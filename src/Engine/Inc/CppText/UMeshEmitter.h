    void Initialize(INT InMaxParticles) override;
    INT UpdateParticles(FLOAT DeltaTime) override;
    // slot 0x9c.
    virtual INT RenderParticles(struct FActorRenderData* Data, class FLevelSceneNode* SceneNode, TMemLink<class FDynamicLight*>* Lights, class FRenderInterface* RI) override;
