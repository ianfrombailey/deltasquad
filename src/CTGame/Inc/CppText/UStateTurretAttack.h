    // 0x00221fb5. the icon and text of the pawn's marker.
    bool ModifySquadActionInfo(INT& IconX, INT& IconY, FString& Info) override;
    // 0x0021fa6d. a noise turns the turret to it; four kills changes the marker's cue.
    UBOOL ProcessStimulus(UStimulus* Stimulus) override;
    // 0x0021fb48
    UBOOL OnActivate() override;
    // 0x0021fc42. queues the dismount as a reflex.
    UBOOL OnShutdown() override;
    // 0x0021fcbf. with no enemy, looks at the loudest stimulus or a random nav point.
    void UpdateSelf(FLOAT DeltaTime) override;
