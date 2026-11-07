    UGOAL_PlaySound() = default;
    // 0x00210b1d. a cue through the squad's voice queue.
    UGOAL_PlaySound(BYTE InAudioCue, AActor* InCueSubject, FLOAT InCueInterval, FLOAT InCueTimeout)
    {
        Sound = nullptr;
        AudioCue = InAudioCue;
        CueSubject = InCueSubject;
        CueInterval = InCueInterval;
        WaitToFinish = 0;
        UseSquadQueue = 1;
        CueTimeout = InCueTimeout;
    }
    // 0x0020735b. a cue through the pawn.
    UGOAL_PlaySound(BYTE InAudioCue, FLOAT InCueInterval, UBOOL bInWaitToFinish)
    {
        Sound = nullptr;
        AudioCue = InAudioCue;
        CueInterval = InCueInterval;
        CueTimeout = 1e10f;
        WaitToFinish = bInWaitToFinish;
        UseSquadQueue = 0;
    }
    // 0x001fff21
    UBOOL IsLatent() const override { return WaitToFinish; }
    // 0x00216f01. the sound, or the cue through the squad's voice queue or the pawn.
    void OnActivate() override;
    // 0x00216ed1
    BYTE UpdateSelf(FLOAT DeltaTime) override;
