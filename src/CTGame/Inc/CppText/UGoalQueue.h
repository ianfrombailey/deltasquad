    // EGoalStatus
    enum
    {
        GS_Inactive,
        GS_PlanFailure,
        GS_ExecutionFailure,
        GS_InProgress,
        GS_Success,
    };

    // 0x00201add. CT's name.
    void AddGoal(UGoalObject* Goal);
    // 0x00201b04. CT's name.
    void AddGoalToFront(UGoalObject* Goal);
    // 0x00201b2b. CT's name. sorted by utility, highest first; a goal that takes over the front deactivates the old one.
    void InsertGoalByUtility(UGoalObject* Goal);
    // 0x00201a47. CT's name. deactivates and deletes the goal.
    UBOOL RemoveGoal(UGoalObject* Goal);
    // 0x00201a1e. CT's name. deactivates the front goal if it was started.
    void Suspend();
    // 0x00201bef. CT's name. deletes the front goal; a squad member's goal that changed its action text tells the squad.
    void PopFront();
    // 0x00201ca0. CT's name. empties the queue, except while garbage is collected.
    void Clear();
    // 0x00201cc2. CT's name. runs goals from the front until a latent one is in progress; returns an EGoalStatus.
    BYTE UpdateSubgoals(FLOAT DeltaTime);

    // 0x00201aae. CT's name.
    void Destroy() override;
    // 0x002019c9. CT's name.
    void DebugOutput(FOutputDevice& Ar) override;

    // 0x00201d64. CT's name.
    virtual void FixupSubObjectPointers();
    // 0x00201b9b. CT's name. a state's own queue tells the bot's current state.
    virtual void GoalDeletionCallback(UGoalObject* Goal);
    // 0x00070cad. CT's name.
    virtual UBOOL IsGoal() const { return 0; }
    // 0x002019ff. CT's name.
    virtual void DebugDraw(class FLineBatcher& Batcher);
    // 0x00201bca. CT's name. a state's own queue asks the bot's current state.
    virtual UBOOL Replan();
