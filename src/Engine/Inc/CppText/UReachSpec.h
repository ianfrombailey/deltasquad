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
