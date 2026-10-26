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
