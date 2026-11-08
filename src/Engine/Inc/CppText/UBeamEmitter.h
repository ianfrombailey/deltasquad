    // slot 0x9c.
    virtual INT RenderParticles(struct FActorRenderData* Data, class FLevelSceneNode* SceneNode, TMemLink<class FDynamicLight*>* Lights, class FRenderInterface* RI) override;
    // 0x00147c22, slot 0xa0. finds the actor each end point names by tag.
    virtual void FindBeamEndActors();
    // 0x001467f1, slot 0xa4. writes one quad strip for one sheet of one particle's beam and returns its vertices.
    virtual INT FillBeamSheet(void* Dest, INT Sheet, INT ParticleIndex, const FVector& ViewOrigin);
