    // 0x00032743. CT's name.
    UBOOL IsGoal() const override { return 1; }
    // 0x00070cad. CT's name.
    virtual AActor* GetSubject() const { return nullptr; }
    // 0x001ffb09. CT's name. clears the subgoals and stops the goal if it is running (status 3).
    virtual void Deactivate();
