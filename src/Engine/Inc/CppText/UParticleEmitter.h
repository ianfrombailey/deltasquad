    // 0x000c5415, slot 0x9c. draws the particles and returns how many; each emitter type draws its own.
    virtual INT RenderParticles(struct FActorRenderData* Data, class FLevelSceneNode* SceneNode, TMemLink<class FDynamicLight*>* Lights, class FRenderInterface* RI);
    // 0x000c51df. CT's name. starts the emitter over with no particles and a new initial delay and reset time.
    virtual void Reset();
    // 0x000c53c0, slot 0x88. CT's name.
    virtual void SetStartLocationRange(FLOAT XMax, FLOAT XMin, FLOAT YMax, FLOAT YMin, FLOAT ZMax, FLOAT ZMin);
