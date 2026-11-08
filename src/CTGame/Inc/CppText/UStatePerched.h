    // 0x00222cfa. detaches once NextDetachTime passes.
    UBOOL UpdatePre(FLOAT DeltaTime) override;
    // 0x00222d3b. snaps to a perch within 300 and holds it in idle state 4 (ceiling) or 5 (wall).
    UBOOL OnActivate() override;
    // 0x00222f10. detaches through the reflex queue, then restores the pawn once the queue is empty.
    UBOOL OnShutdown() override;
    // 0x00222e89. groups 1, 4, 9, 10 and 12 wake it; group 14 starts the detach timer.
    UBOOL ProcessStimulus(UStimulus* Stimulus) override;
