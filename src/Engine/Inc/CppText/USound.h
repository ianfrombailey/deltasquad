    void Serialize(FArchive& Ar) override;
    // 0x000704e9. a duration not known yet is asked of the audio subsystem.
    virtual FLOAT GetDuration();
    // 0x00070cad, slot 0x88. CT's name.
    virtual const TCHAR* GetFilename() { return nullptr; }
    // 0x00074cc8, slot 0xb0. CT's name.
    virtual FLOAT GetFadeInTime() { return 0.f; }
    // 0x00074cc8, slot 0xb4. CT's name.
    virtual FLOAT GetFadeOutTime() { return 0.f; }
    // 0x000afd8c, slot 0xb8, empty in the base. CT's name.
    virtual void SetFadeOverrides(FLOAT InTime, BYTE InType, FLOAT OutTime, BYTE OutType) {}
    // 0x00052bf0, slot 0xbc, empty in the base. CT's name.
    virtual void DoneFadeOverrides() {}
    // 0x00074ccf, slot 0xc0. CT's name.
    virtual USound* SelectSound(BYTE Campaign, INT Flags) { return this; }
    // 0x00074cd4, slot 0xc4. CT's name. only a multisound has one.
    virtual USound* GetBattleWonMusic();
    // 0x00074d05, slot 0xc8. CT's name. only a multisound has one.
    virtual USound* GetBattleLostMusic();
    // 0x00070560. CT's name unknown. whether the sound suits the battle state and campaign.
    UBOOL CanSelect(UBOOL bInBattle, BYTE Campaign) const;
