    // 0x000f69ff, slot 0x80
    void PostEditPaste() override;
    // 0x000f65ec
    void PostEditChange() override;
    // 0x000f69c4. CT's name.
    class UReachSpec* GetReachSpecTo(ANavigationPoint* Nav);
    // 0x000f4c54
    INT AddMyMarker(AActor* Scout) override;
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
    // the path builder's virtuals, in CT's order from slot 0x1e0.
    // 0x000f6a15. nonzero when no link may be made to Nav.
    virtual UBOOL ProscribedPathTo(ANavigationPoint* Nav);
    // 0x000f75c1
    virtual void addReachSpecs(APawn* Scout, UBOOL bOnlyChanged);
    // 0x000f7a04
    virtual void addReachSpecTo(ANavigationPoint* Nav, APawn* Scout);
    // 0x0005ec28
    virtual void PostaddReachSpecs(APawn* Scout) {}
    // slot 0x1f0. CT's name.
    virtual void InitForPathFinding() {}
    // 0x0003ed42
    virtual void SetupForcedPath(APawn* Scout, UReachSpec* Path) {}
    // 0x000f7754
    virtual void ClearPaths();
    // 0x00052bf0
    virtual void FindBase() {}
    // 0x000f74c1
    virtual void ClearNodeInfo();
    // 0x000f6b20
    virtual UBOOL IsIdentifiedAs(FName InName);
    // 0x000f7333
    virtual UBOOL ReviewPath(APawn* Scout);
    // 0x000f6ea7
    virtual void AdjustRadius();
    // 0x000f7844
    virtual void RemoveObstructed();
    // 0x000f6611
    UBOOL ShouldBeBased();
    // 0x000f71ed
    UBOOL CanReach(ANavigationPoint* Dest, FLOAT Dist);
    // 0x000f6bee
    UBOOL FindAlternatePath(UReachSpec* StraightPath, INT AccumulatedDistance);
    // 0x000f7571
    void CleanUpPruned();
    // 0x000f776a
    INT PrunePaths();
    // 0x000f787f
    void FixupPostMoveOrSpawn();
    // 0x000f795e
    void Spawned() override;
    // 0x000f79c8
    void PostEditMove() override;
    // 0x0019d61c (name invented). 1 if the radius could shrink.
    UBOOL ReduceRadius(FLOAT Amount);
    // 0x001281df
    void CheckForErrors() override;
