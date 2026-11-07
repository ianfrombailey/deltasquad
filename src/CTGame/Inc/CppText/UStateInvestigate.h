    // 0x0022125a
    void Destroy() override;
    // 0x00221ca7
    void DebugOutputSelf(FOutputDevice& Ar) override;
    // 0x0022127f
    void FixupSubObjectPointers() override;
    // 0x0022129d
    void OnResume() override;
    // 0x002212cd
    UBOOL OnShutdown() override;
    // drops the stimulus reference, deleting the stimulus with its last one (inlined on the xbox).
    void ReleaseStimulus();
    // 0x00221ce3. a hostile sound is reacted to first.
    UBOOL OnActivate() override;
    // 0x00221325. a stronger stimulus takes over from the current one.
    FLOAT EstimateUtility(ACTBot* InBot, const ULocalSituation* Situation) override;
    // 0x00221c62. plans once for the stimulus, then forgets it when the goals run out.
    void UpdateSelf(FLOAT DeltaTime) override;
    // 0x002213c5
    void Plan();
