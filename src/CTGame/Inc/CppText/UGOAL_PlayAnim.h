    UGOAL_PlayAnim() = default;
    // 0x00216bbc
    UGOAL_PlayAnim(FName InSequence, FName InBone, UBOOL bInLoop, FLOAT InTime, UBOOL bInDisableImpactAnims, INT InChannel)
    {
        Sequence = InSequence;
        Bone = InBone;
        Channel = InChannel;
        Time = InTime;
        bLoop = bInLoop;
        DisableImpactAnims = bInDisableImpactAnims;
    }
    // 0x00216c0f. a bone alias of the mesh is resolved first; a root animation on channel 3 that moves the pawn
    // counts as a dodge.
    void OnActivate() override;
    // 0x00216dc7. stops the animation if it still plays and restores the pawn's impact settings.
    void Deactivate() override;
    // 0x00216b43. runs until the animation ends, or a looping one's time is up.
    BYTE UpdateSelf(FLOAT DeltaTime) override;
