    // 0x00210af4. the corpse gets its own save flag back.
    void Destroy() override;
    // 0x00210b65
    void Deactivate() override;
    // 0x00210b8d. walks up to the corpse, shoots or kicks it, and says so.
    void OnActivate() override;
    // 0x00210d22. a corpse that was only incapacitated bleeds out.
    BYTE UpdateSelf(FLOAT DeltaTime) override;
