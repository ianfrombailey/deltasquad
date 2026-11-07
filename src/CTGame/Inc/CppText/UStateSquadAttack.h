    // 0x002248d4. CT's name.
    void OnResume() override;
    // 0x00224b45. CT's name.
    UBOOL OnActivate() override;
    // 0x00225185. CT's name.
    UBOOL OnShutdown() override;
    // 0x00224943. CT's name.
    void UpdateSelf(FLOAT DeltaTime) override;
    // 0x00224dd1, slot 0xc0. CT's name. the next move mode's id; Excluded is unused here.
    virtual INT ComputeMoveMode(INT Excluded);
    // 0x00224cfa, slot 0xc4. CT's name. true when a weapon change goal was queued.
    virtual UBOOL SelectWeapon();
