    // 0x0014366f, slot 0x88. a turret anchors on its first nav point.
    ANavigationPoint* GetAnchor() override;
    // 0x0010559e
    UBOOL ShouldTrace(AActor* SourceActor, DWORD TraceFlags) override;
    // 0x0010ac68, xbox slot 0x1fc (name invented). whether Target is inside the yaw limits.
    virtual UBOOL IsTargetInYawRange(const FVector& Target);
