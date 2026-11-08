    // slot 0x9c.
    virtual INT RenderParticles(struct FActorRenderData* Data, class FLevelSceneNode* SceneNode, TMemLink<class FDynamicLight*>* Lights, class FRenderInterface* RI) override;
    // 0x0014d488, slot 0xa4. width scale at a relative time.
    virtual FLOAT GetWidthScale(FLOAT RelativeTime);
    // 0x0014d428, slot 0xa8. always 1 on the Xbox.
    virtual FLOAT GetPointWidthScale(FLOAT RelativeTime, INT PointIndex);
    // 0x0014d4a5, slot 0xa0.
    virtual void GetNewRibbonPoint(FVector* Location, FVector* Axis, FLOAT* Width);
