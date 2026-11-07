    // 0x0005f111. CT's name.
    ANavigationPoint* GetAnchor() override { return this; }
    // 0x000f641a. CT's name. blocking rebuilds the level's blocked regions; unblocking only joins this node's region
    // with its neighbours' in the matrix.
    void SetBlocked(UBOOL bNewBlocked);
    // CT's name; inlined everywhere on the xbox. the node costs more while it is reserved.
    void ReserveNode(APawn* P)
    {
        referenceCount++;
        ExtraCost += 200000;
        MostRecentOccupant = P;
    }
    // 0x000f653b. CT's name.
    void ReleaseNode(APawn* P);
    // 0x000fd777
    UBOOL eventSuggestMovePreparation(APawn* Other)
    {
        static FName NAME_SuggestMovePreparation(TEXT("SuggestMovePreparation"), FNAME_Intrinsic);
        struct { APawn* Other; UBOOL ReturnValue; } Parms{Other, 0};
        ProcessEvent(FindFunctionChecked(NAME_SuggestMovePreparation), &Parms);
        return Parms.ReturnValue;
    }
    // 0x000f6854. CT's name. the link whose end best lines up with the way to Dest, above MinDot and usable by P
    // when given.
    UReachSpec* GetLinkTowards(const FVector& Dest, APawn* P, FLOAT MinDot);
    // 0x000321a4. CT's name.
    virtual UBOOL CanBeValidAnchorFor(APawn* P) { return !bBlocked; }
    // inlined on the xbox. a lighter reservation than ReserveNode.
    void ReserveAnchor(APawn* P)
    {
        referenceCount++;
        ExtraCost += 500;
        MostRecentOccupant = P;
    }
    // 0x000f6569
    void ReleaseAnchor(APawn* P);
    // 0x000321b4, slot 0x204. CT's name.
    virtual UBOOL IsValidForTarget(const FVector& Target) { return bEnabled; }
    // 0x000321c3, slot 0x20c. CT's name unknown. nobody holds it.
    virtual UBOOL IsNodeFree();
    // 0x000f6de5. CT's name.
    UReachSpec* GetLinkTowardsObjective();
    // 0x000f6e40. CT's name.
    ANavigationPoint* GetNodeCloserToObjective(FLOAT Distance);
    ANavigationPoint* RandomWalk(FLOAT MinDist, FLOAT WalkLength);
