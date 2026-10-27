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
