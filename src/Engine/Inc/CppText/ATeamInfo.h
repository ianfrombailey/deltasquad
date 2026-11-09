    // 0x0003180e. CT's name. 2 (friend) towards its own team, else 0.
    virtual BYTE GetRelationTowards(INT OtherTeam) const { return TeamIndex == OtherTeam ? 2 : 0; }
    // 0x000317f2. CT's name, slot 0x1e4.
    virtual BYTE GetRelationTowards(const ATeamInfo* Other) const { return TeamIndex == Other->TeamIndex ? 2 : 0; }
    // 0x001084fb, slot 0x7c.
    INT* GetOptimizedRepList(BYTE* Recent, void* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel) override;
