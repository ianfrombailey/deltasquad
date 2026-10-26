    // 0x0020ffd1. CT's name. makes the bot's situation and goal queues and its required states.
    void Spawned() override;
    // 0x0020f649
    UStateObject* AddStateObject(UClass* Class);
    // 0x0020f6ad
    UStateScriptWrapper* AddWrapperStateObject(FName WrappedState);
    // 0x0020f6cb
    UStateObject* GetStateObject(UClass* Class, INT bCreate);
    // 0x0020f817
    UStateScriptWrapper* GetWrapperStateObject(FName WrappedState, INT bCreate);
    // 0x0020f873
    void SetScriptingPriority(FLOAT Priority);
    // 0x0020d2e2. waits to land, then plays the animation, ignoring impact animations meanwhile.
    void AddReflexAnimGoal(FName AnimName, FName BoneName, UBOOL bLoop, FLOAT MaxTime, INT Channel) override;
    // 0x0020d374
    void AddReflexSleepGoal(FLOAT MaxTime) override;
    // 0x0020f72c. CT's name.
    void SetMarkerStatePriority(FLOAT Priority, UBOOL bCreate);
    // 0x002069f2. CT's name. the bot decides again on its next tick, unless its state was forced.
    void ForceDecision()
    {
        if (!StateWasForced)
            NextDecisionTime = 0.f;
    }
    // 0x00207c18. CT's name. releases the node it held first; a pawn in idle state 9 is set to 2 on any change.
    void ReserveNode(ANavigationPoint* Node);
    // 0x00207042. CT's name.
    void SetPawnIdle(BYTE IdleState);
    // 0x00200fcb. CT's name. also busy while it has a use for its time.
    UBOOL IsAvailable() const override { return AController::IsAvailable() && BestUtility < 1.f; }
    // 0x00206cde. CT's name. whether a path joins the bot's anchor to the pawn's.
    UBOOL CanPathTo(APawn* Other);
    // 0x0020f76d. CT's name. the bot switches to the state, made when bCreateIfNotFound, and keeps it for TimeLength
    // seconds.
    void ForceState(UClass* StateClass, UBOOL bCreateIfNotFound, FLOAT TimeLength);
    // 0x0020fa56. CT's name. kept for later unless it is handled at once.
    void ReceiveStimulus(UStimulus* Stimulus) override;
    // 0x002076e4. CT's name. the instigator's stimuli other than its death become ST_Invalid.
    void ClearStimuliFromInstigator(APawn* StimInstigator);
    // 0x0020ecb9. CT's name. true when the stimulus was handled.
    UBOOL ProcessStimulus(UStimulus* Stimulus);
    // 0x0020780a. CT's name. the response set for the stimulus's group, from the hostile or benign table.
    BYTE GetStimulusResponse(UStimulus* Stimulus);
    // 0x00207085. CT's name.
    UBOOL CanDodge();
    // 0x00207d27. CT's name.
    void StopShooting();
    // 0x00206a9d. CT's name. drops the move target and the pawn's acceleration, and a flyer's velocity.
    void Stop();
    // 0x0020778d. CT's name. the pawn faces Dir at once and stands still.
    void SnapRotationTo(const FVector& Dir);
    // 0x00207e51. CT's name. a trace from the pawn to Dest hits nothing, or only Ignore.
    UBOOL IsClearTo(const FVector& Dest, UBOOL bActors, UBOOL bLevel, const FVector& Extent, AActor* Ignore);
    // 0x00207eba. CT's name. clear to Dest and, unless flying, with floor under it.
    UBOOL CanMoveTo(const FVector& Dest, AActor* Ignore);
    // 0x0020881d. CT's name. a direction away from From in which the pawn can move Distance: straight away, along a
    // path link, or turned by 45 or 90 degrees either way.
    UBOOL FindLegalMoveDirectionAway(const FVector& From, FVector& OutDir, FLOAT Distance);
    // 0x0020bfee. CT's name.
    void DoMeleeAttack(APawn* Target, UGoalQueue* Queue);
    // 0x00208e53. CT's name. turns away from the stimulus and shields.
    UBOOL DoShieldReaction(UStimulus* Stimulus, UGoalQueue* Queue);
    // 0x0020c242. CT's name. steps away from whoever bumped it, to the side when it was moving.
    UBOOL DoBumpResponse(UStimulus* Stimulus, UGoalQueue* Queue);
    // 0x0020d70a. CT's name. throws a grenade at its feet back, or dives away from it, or shields.
    UBOOL DoGrenadeReaction(UStimulus* Stimulus, UGoalQueue* Queue);
    // 0x0020e732. CT's name.
    void DoReload(UGoalQueue* Queue);
