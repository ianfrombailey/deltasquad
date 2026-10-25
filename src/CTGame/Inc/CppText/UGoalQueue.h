    // 0x00201add. CT's name.
    void AddGoal(UGoalObject* Goal);
    // 0x00201b2b. CT's name. sorted by utility, highest first; a goal that takes over the front deactivates the old one.
    void InsertGoalByUtility(UGoalObject* Goal);
    // 0x00201a47. CT's name. deactivates and deletes the goal.
    UBOOL RemoveGoal(UGoalObject* Goal);
    // 0x00201a1e. CT's name. deactivates the front goal if it was started.
    void Suspend();
    // 0x00201bef. CT's name.
    void PopFront();
    // 0x00201ca0. CT's name. empties the queue, except while garbage is collected.
    void Clear();

    // 0x00070cad. CT's name.
    virtual UBOOL IsGoal() const { return 0; }
