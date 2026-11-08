    // slot 0x9c.
    virtual INT RenderParticles(struct FActorRenderData* Data, class FLevelSceneNode* SceneNode, TMemLink<class FDynamicLight*>* Lights, class FRenderInterface* RI) override;
    // 0x001519b0, slot 0xa0. writes four vertices per active particle.
    virtual void FillVertices(void* Dest, class FLevelSceneNode* SceneNode);
