    // 0x00216a38. looks at the point or turns to the rotation while moving.
    void OnActivate() override;
    // 0x0021694a
    void Deactivate() override;
    // 0x00216969. done once there and turned, or the move timer is 2 seconds past.
    BYTE UpdateSelf(FLOAT DeltaTime) override;
