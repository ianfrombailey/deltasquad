    // 0x002176a5
    void DebugOutput(FOutputDevice& Ar) override;

    // 0x00217696
    virtual void FixupSubObjectPointers();
    // 0x0005ec28 (empty). the goal queues pass it on while the goal is still in them.
    virtual void GoalDeletionCallback(UGoalObject* Goal) {}
    // 0x00070cb0
    virtual UBOOL ProcessStimulus(UStimulus* Stimulus) { return 0; }
    // 0x0005ec28 (empty)
    virtual void UpdateGestures(FLOAT DeltaTime) {}
    // 0x00032743
    virtual UBOOL CanShutdown() { return 1; }
    // 0x00200185
    virtual FColor DebugColor() const;
    // 0x00070cad
    virtual UBOOL Replan() { return 0; }
    // 0x0020019b
    virtual void DebugDraw(class FLineBatcher& Batcher);
    // 0x001ffb1d
    virtual bool ModifySquadActionInfo(INT& Unknown1, INT& Unknown2, FString& Info) { return false; }
    // 0x00052bf0 (empty)
    virtual void OnResume() {}
    // 0x00032743
    virtual UBOOL OnActivate() { return 1; }
    // 0x00032743
    virtual UBOOL OnShutdown() { return 1; }
    // 0x002175fc
    virtual void OnSetup();
    // 0x00052bf0 (empty)
    virtual void SetupGoals() {}
    // 0x0022055c
    virtual FLOAT EstimateUtility(ACTBot* InBot, const ULocalSituation* Situation) { return 0.f; }
    // 0x000c8eb5
    virtual UBOOL UpdatePre(FLOAT DeltaTime) { return 1; }
    // 0x0005ec28 (empty)
    virtual void UpdateSelf(FLOAT DeltaTime) {}

    // 0x002074fc
    void Setup(ACTBot* InBot);
    // 0x0021763b. CT's name.
    void ClearGoals() { Goals->Clear(); }
    // 0x002026f8. CT's name. the bot's current state, and not shutting down.
    UBOOL IsActive() const { return Bot->CurrentState == this && Bot->Phase != 3; }
    // 0x00217625. CT's name. a top level goal on the state's queue.
    void AddGoal(UGoalObject* Goal);
    // 0x00217609. CT's name. a top level goal on the bot's gesture queue.
    void AddGestureGoal(UGoalObject* Goal);
    // 0x00217643. CT's name. runs the goals; finished goals end in UpdateSelf, failed ones in a replan.
    void Update(FLOAT DeltaTime);
