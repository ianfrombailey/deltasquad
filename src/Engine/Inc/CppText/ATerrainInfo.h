    // 0x00067f89
    void PrecacheLayerWeights();
    // 0x00062985
    void CalcLayerTexCoords();
    // 0x00069661
    void UpdateVertices(FLOAT Time, INT StartX, INT StartY, INT EndX, INT EndY);
    // 0x0006cb7a
    void UpdateSectors(INT StartX, INT StartY, INT EndX, INT EndY, UBOOL bUpdateLighting);
    // 0x000680f3
    void CombineLayerWeights();
    // 0x00062586
    _WORD GetHeightmap(INT X, INT Y);
    // 0x00062295
    FVector HeightmapToWorld(const FVector& V) const;
    // 0x00062645
    FVector GetVertexNormal(INT X, INT Y);
    // 0x000624a4. Layer -1 is the heightmap, -2 uses Texture's own coordinates.
    BYTE GetLayerAlpha(INT X, INT Y, INT Layer, UTexture* Texture);
    // 0x0006a12c
    INT GetRenderCombination(TArray<INT>& InLayers, INT RenderMethod);
    // 0x0006a7d9
    void GenerateDecorations(INT iSector);
    // 0x0006cca3
    void Update(FLOAT Time, INT StartX = 0, INT StartY = 0, INT EndX = 0, INT EndY = 0, UBOOL bUpdateLighting = 0);
    // 0x00070064
    UPrimitive* GetPrimitive() override;
    void Serialize(FArchive& Ar) override;
    void PostLoad() override;
    // 0x0006c7d4
    void SetupSectors();
    // 0x00062350. CT's name. builds ToWorld and ToHeightmap from TerrainScale and Location.
    void CalcCoords();
    // 0x0006ff9a
    ATerrainInfo();
    // 0x00061a96
    void Destroy() override;
    // 0x00070194
    void PostEditChange() override;
    // 0x0006832d. 0 on a hit. hidden quads are skipped unless bHiddenQuads (name invented).
    UBOOL LineCheck(FCheckResult& Result, const FVector& End, const FVector& Start, const FVector& Extent, DWORD TraceFlags, UBOOL bHiddenQuads);
    // 0x00069135. 0 on a hit: a line down through the box's height, with Location raised back by the half height.
    UBOOL PointCheck(FCheckResult& Result, const FVector& Location, const FVector& Extent, UBOOL bHiddenQuads);
    // 0x000644d3. 1 when either triangle of quad (X, Y) is hit closer than Result's hit.
    UBOOL LineCheckWithQuad(INT X, INT Y, FCheckResult& Result, const FVector& End, const FVector& Start, const FVector& Extent, DWORD TraceFlags, UBOOL bHiddenQuads);
    // a world point in heightmap units (inlined on the xbox)
    FVector WorldToHeightmap(const FVector& V) const
    {
        const FVector P = V - ToHeightmap[0];
        return FVector(P | ToHeightmap[1], P | ToHeightmap[2], P | ToHeightmap[3]);
    }
    // 0x00061a84. CT's name. the index of heightmap point (X, Y) in Vertices.
    INT GetGlobalVertex(INT X, INT Y) { return X + Y * HeightmapX; }
    // 0x000621fd
    UBOOL GetQuadVisibilityBitmap(INT X, INT Y);
    // 0x00062233. whether the quad's diagonal runs from (X + 1, Y) to (X, Y + 1).
    UBOOL GetEdgeTurnBitmap(INT X, INT Y);
    // 0x00062269
    UMaterial* GetQuadDomMaterialBitmap(INT X, INT Y);
    // 0x000625e2. heightmap point (X, Y) in its sector's vertex stream.
    FTerrainVertex* GetVertexFromStreamData(INT X, INT Y);
    // 0x0012800c
    void CheckForErrors() override;
