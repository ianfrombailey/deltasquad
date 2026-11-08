    // 0x00222a45. stops the pawn, plays Shutdown and drops it to PHYS_None.
    UBOOL OnActivate() override;
    // 0x00222b33. plays Startup through the reflex queue, then restores the pawn once the queue is empty.
    UBOOL OnShutdown() override;
