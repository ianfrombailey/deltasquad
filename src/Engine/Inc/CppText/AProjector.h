    // 0x000779f8
    UPrimitive* GetPrimitive() override;
    // 0x000764ad
    UBOOL ShouldTrace(AActor* SourceActor, DWORD TraceFlags) override;
    // 0x0007b7be. projects onto the actors and terrain in range; dedicated servers skip it.
    virtual void Attach();
    // 0x00079fa8. CT's name. lets go of the render info, which keeps projecting until it expires; Force also clears
    // Unknown8.
    virtual void Detach(UBOOL Force);
    // 0x0007a023. CT's name. lets go of the render info without touching its times.
    virtual void Abandon();
    // 0x0007645f. CT's name. takes the first empty ExclusionList slot; fails when all four are used.
    UBOOL ExcludeActor(AActor* Actor);
    // 0x0007648a. CT's name.
    UBOOL IsActorExcluded(AActor* Actor);
    // 0x00076458
    virtual UMaterial* GetProjTexture() { return ProjTexture; }
