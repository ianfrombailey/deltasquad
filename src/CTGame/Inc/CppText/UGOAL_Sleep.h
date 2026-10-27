    UGOAL_Sleep() = default;
    // 0x00217140
    explicit UGOAL_Sleep(FLOAT InTime) { Time = InTime; }
    // 0x0021715f. a random time between the two.
    UGOAL_Sleep(FLOAT MinTime, FLOAT MaxTime) { Time = appRand() * (MaxTime - MinTime) * (1.f / 32767.f) + MinTime; }
    // 0x0021711e
    BYTE UpdateSelf(FLOAT DeltaTime) override
    {
        Time -= DeltaTime;
        return Time >= 0.f ? GS_InProgress : GS_Success;
    }
