    // 0x0002cebd. the shader's first texture's.
    INT MaterialUSize() override;
    // 0x0002cc93
    INT MaterialVSize() override;
    // 0x0002cede
    UBOOL RequiresSorting() override;
    // 0x00070cb0, slot 0xac. loads the wrapper's settings into its shader and hands that to the renderer.
    virtual INT SetupShaderWrapper(FRenderInterface* RI) { return 0; }
