    // 0x0009db22
    void PostEditChange() override;
    // 0x0009db0c
    UBOOL RequiresSorting() override { return FrameBufferBlending != 0 && (FrameBufferBlending < 7 || FrameBufferBlending == 8); }
