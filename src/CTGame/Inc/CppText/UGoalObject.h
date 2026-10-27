    // 0x00032743. CT's name.
    UBOOL IsGoal() const override { return 1; }
    // 0x00200d2c. CT's name. the goal's class and subject.
    void DebugOutputSelf(FOutputDevice& Ar) override;
    // 0x00070cad. CT's name.
    virtual AActor* GetSubject() const { return nullptr; }
    // 0x00047d0a. CT's name. a latent goal stops the queue while it runs.
    virtual UBOOL IsLatent() const { return 1; }
    // 0x001ffb09. CT's name. clears the subgoals and stops the goal if it is running.
    virtual void Deactivate();
    // 0x001ffb1d. CT's name. true when it changed the squad action text.
    virtual bool ModifySquadActionInfo(INT& Unknown1, INT& Unknown2, FString& Info) { return false; }
    // 0x00052bf0 (empty). CT's name.
    virtual void OnActivate() {}
    // 0x002164d4. CT's name.
    virtual BYTE PreUpdate(FLOAT DeltaTime) { return GS_InProgress; }
    // 0x0021724e. CT's name. runs once the subgoals succeed.
    virtual BYTE UpdateSelf(FLOAT DeltaTime) { return GS_Success; }

    // 0x00201d88. CT's name. PreUpdate, then the subgoals, then UpdateSelf.
    BYTE Update(FLOAT DeltaTime);
