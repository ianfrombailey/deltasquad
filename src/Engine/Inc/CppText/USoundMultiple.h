    void Serialize(FArchive& Ar) override;
    // 0x00070fe0. the first sound's; the rendered sound's is only refreshed.
    FLOAT GetDuration() override;
    // 0x000705dc. the rendered sound's. the xbox's call has no check for none.
    const TCHAR* GetFilename() override { return RenderedSound->GetFilename(); }
    // 0x00072f71. picks a member, in order or by likelihood among those that suit.
    USound* SelectSound(BYTE Campaign, INT Flags) override;
    // 0x00076251
    USound* GetBattleWonMusic() override { return BattleWonMusic; }
    // 0x00076255
    USound* GetBattleLostMusic() override { return BattleLostMusic; }
