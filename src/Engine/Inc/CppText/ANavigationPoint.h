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
