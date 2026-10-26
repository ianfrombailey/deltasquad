    // 0x0007d7b8. CT's name. both limits sit at the desired angle; KHingeType 1 holds it, 2 drives the motor.
    void KUpdateConstraintParams() override;
    // 0x0007d630. a controlled hinge drives towards its desired angle; every hinge reports its angle.
    void preKarmaStep(FLOAT DeltaTime) override;
