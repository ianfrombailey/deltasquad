    // 0x000c846c
    UMovieTexture();
    // 0x000c8161
    void Destroy() override;
    // 0x000c8183
    void PostEditChange() override;
    // 0x000c83e1, slot 0xc4
    void ConstantTimeTick() override;
    // 0x000c88e2, slot 0xe0. opens the movie named by MovieFilename and sizes the texture to it.
    virtual void InitializeMovie();
