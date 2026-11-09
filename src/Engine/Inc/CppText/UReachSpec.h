    // 0x0019dd51. CT's name. the end's link back to the start, or null for a one way link.
    UReachSpec* GetReturnLink() const;
    // 0x0019d5be. CT's name. whether the pawn fits the end and can make the moves the link needs.
    UBOOL CanPawnTravelLink(APawn* P) const;
    // 0x0019df34. CT's name. Fraction is how far along the link the point lies.
    FVector ClosestPointOnLinkLine(const FVector& Point, FLOAT& Fraction) const;
    // 0x0019e2e3. CT's name. within the height and the width (from the radii of the ends) of the link.
    UBOOL IsInsideFatLink(const FVector& Point) const;
    // 0x0019e02f. CT's name. the link's width at the point, from the radii of the ends.
    FLOAT LocalWidth(const FVector& Point) const;
    // 0x0019d54a
    void Init();
    // 0x0019d55d. every move this link needs is one Spec needs too.
    UBOOL operator<=(const UReachSpec& Spec) const;
    // 0x0019e406
    UBOOL defineFor(ANavigationPoint* Begin, ANavigationPoint* Dest, APawn* Bot);
    // 0x0019e08b
    UBOOL findBestReachable(AScout* Scout);
    // 0x0019dd8e
    UBOOL PlaceScout(AScout* Scout);
    // 0x0019d64a (name invented). both edges of the link are clear.
    UBOOL IsPathClear();
    // 0x0019d947
    void AdjustRadii();
    // 0x0019dd01
    void MarkObstructed();
