    // 0x0019dd51. CT's name. the end's link back to the start, or null for a one way link.
    UReachSpec* GetReturnLink() const;
    // 0x0019d5be. CT's name. whether the pawn fits the end and can make the moves the link needs.
    UBOOL CanPawnTravelLink(APawn* P) const;
