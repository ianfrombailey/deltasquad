    // the inertia of a unit mass, xx xy xz yy yz zz, and the centre of mass in karma units (names invented)
    FLOAT           InertiaTensor[6];
    FVector         CenterOfMass;
    FKAggregateGeom AggGeom;

    void Serialize(FArchive& Ar) override;
    // 0x0008763d
    void DrawDebug(class FRenderInterface* RI, DWORD ShowFlags);
