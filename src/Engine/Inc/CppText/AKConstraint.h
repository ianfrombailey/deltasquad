    // 0x00070cad
    McdModel* getKModel() const override { return nullptr; }
    // 0x00086d0f
    void physKarma(FLOAT DeltaTime) override;
    // 0x0007f3d9
    void PostEditMove() override;
    // 0x0007d6dd
    virtual MdtConstraint* getKConstraint() const { return KConstraintData; }
