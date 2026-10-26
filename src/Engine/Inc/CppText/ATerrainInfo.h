    // 0x00070064
    UPrimitive* GetPrimitive() override;
    void Serialize(FArchive& Ar) override;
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
