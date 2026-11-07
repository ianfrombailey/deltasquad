    // 0x002006c6. green.
    FColor DebugColor() const override;
    // 0x002232b3
    UBOOL OnShutdown() override;
    // 0x002237c7. while active, plans again from nothing.
    UBOOL Replan() override;
    // 0x002237f6
    void UpdateSelf(FLOAT DeltaTime) override;
    // 0x0022357f
    void Plan();
    // 0x00223368. the leader signals a stance change; everyone runs and fights.
    UBOOL OnActivate() override;
    // 0x002237fe. CT's name.
    FLOAT EstimateUtility(ACTBot* InBot, const ULocalSituation* Situation) override;
