    UGOAL_ChangePhysics() = default;
    // 0x0020716f
    UGOAL_ChangePhysics(INT InChangeFlags, const FPhysicsData& InData)
    {
        NewPhysicsData = InData;
        ChangeFlags = InChangeFlags;
    }
    // 0x00208254. only the physics mode changes.
    explicit UGOAL_ChangePhysics(BYTE InPhysics)
    {
        NewPhysicsData.Physics = InPhysics;
        ChangeFlags = 1;
    }
