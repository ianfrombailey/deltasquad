    // 0x002010ed. CT's name.
    BYTE GetRelationTowards(INT OtherTeam) const override { return RelationTowards[OtherTeam]; }
    // 0x002010d8. slot 0x1e4.
    BYTE GetRelationTowards(const ATeamInfo* Other) const override { return RelationTowards[Other->TeamIndex]; }
