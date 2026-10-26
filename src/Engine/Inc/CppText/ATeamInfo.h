    // 0x0003180e. CT's name. 2 (friend) towards its own team, else 0.
    virtual BYTE GetRelationTowards(INT OtherTeam) const { return TeamIndex == OtherTeam ? 2 : 0; }
