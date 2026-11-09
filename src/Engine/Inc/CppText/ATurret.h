    // 0x0010559e
    UBOOL ShouldTrace(AActor* SourceActor, DWORD TraceFlags) override;
    // 0x0010ac68, xbox slot 0x1fc (name invented). whether Target is inside the yaw limits.
    virtual UBOOL IsTargetInYawRange(const FVector& Target);
