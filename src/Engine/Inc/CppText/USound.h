    // 0x000761f0. the duration is found the first time it is asked for.
    USound();
    void Serialize(FArchive& Ar) override;
    // 0x000704e9. a duration not known yet is asked of the audio subsystem.
    virtual FLOAT GetDuration();
    // 0x00070520. the audio subsystem lets go of it first.
    void Destroy() override;
    // slot 0x78. CT's name. shared code on the xbox.
    virtual UBOOL IsValid() { return 1; }
    // 0x0007053e, slot 0x7c. CT's name.
    virtual TLazyArray<BYTE>& GetData() { return Data; }
    // 0x00070542, slot 0x80. CT's name.
    virtual FName GetFileType() { return FileType; }
    // slot 0x84. CT's name. shared code on the xbox.
    virtual void SetFileType(FName InFileType) { FileType = InFileType; }
    // slot 0x8c. CT's name. shared code on the xbox.
    virtual INT GetOriginalSize() { return OriginalSize; }
    // 0x00070552, slot 0x90. CT's name.
    virtual INT GetHandle() { return Handle; }
    // 0x00070556, slot 0x94. CT's name.
    virtual void SetHandle(INT InHandle) { Handle = InHandle; }
    // 0x00074cba, slot 0x98. CT's name.
    virtual INT GetXBBankHandle() { return XBBankHandle; }
    // 0x00074cbe, slot 0x9c. CT's name.
    virtual void SetXBBankHandle(INT InHandle) { XBBankHandle = InHandle; }
    // 0x00070512, slot 0xa8. CT's name.
    virtual void SetDuration(FLOAT InDuration) { Duration = InDuration; }
    // 0x000704de, slot 0xac. CT's name.
    virtual void Load() { GetData().Load(); }
    // slot 0xcc. CT's name. shared code on the xbox.
    virtual BYTE GetFadeInType() { return 0; }
    // slot 0xd0. CT's name. shared code on the xbox.
    virtual BYTE GetFadeOutType() { return 0; }
    // 0x00070f6f. name invented. the params' xbox radius when set, else their radius.
    FLOAT GetRadius();
    // slot 0xd4. CT's name. shared code on the xbox.
    virtual USound* GetRenderedSound() { return this; }
    // 0x00071ce4, slot 0xa4. CT's name. the sound's params, else the default ones.
    virtual UAudioParams* GetParams();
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
    // slot 0xd8. name invented.
    virtual void ResetTotalLikelihood(UBOOL bForce) {}
    // 0x00070560. CT's name unknown. whether the sound suits the battle state and campaign.
    UBOOL CanSelect(UBOOL bInBattle, BYTE Campaign) const;
