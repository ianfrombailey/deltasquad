    // 0x00132f90. watches for a local player looking at SeenActor.
    void TickAuthoritative(FLOAT DeltaSeconds) override;
    // 0x001307b4
    void eventPlayerSeesMe(class APlayerController* P)
    {
        struct { class APlayerController* P; } Parms;
        Parms.P = P;
        ProcessEvent(FindFunctionChecked(FName(TEXT("PlayerSeesMe"), FNAME_Add)), &Parms);
    }
