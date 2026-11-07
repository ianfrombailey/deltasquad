    // 0x00227bda. the marker's icon and action text.
    bool ModifySquadActionInfo(INT& IconX, INT& IconY, FString& Info) override;
    // 0x00226e53. keeps the bot on the marker's node and hands it the marker's weapon.
    UBOOL OnActivate() override;
    // 0x00226f77. the rifle back, and the pawn's default aim and sight.
    UBOOL OnShutdown() override;
    // 0x00227315
    UBOOL ProcessStimulus(UStimulus* Stimulus) override;
    // 0x002276da
    void UpdateSelf(FLOAT DeltaTime) override;
    // 0x00227030. CT's name. the marker's weapon far from the enemy, the rifle close to it.
    void SelectWeapon();
    // 0x0022720c. CT's name.
    void ChooseEnemy();
    // 0x0022721f. CT's name. stands to reload with the upper body only.
    void DoReload();
