    UGOAL_WaitForEvent() = default;
    // 0x00217486
    explicit UGOAL_WaitForEvent(FName InEvent)
    {
        Triggered = 0;
        Event = InEvent;
    }
    // 0x0021745f. the bot takes the event as its hidden tag.
    void OnActivate() override;
    // 0x002174a5
    void Deactivate() override;
    // 0x00217475
    BYTE UpdateSelf(FLOAT DeltaTime) override { return Triggered ? GS_Success : GS_InProgress; }
