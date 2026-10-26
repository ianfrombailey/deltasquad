    // 0x000f86f0. CT's name. the default object of the stance class.
    USquadStance* GetStanceParams() const;
    // 0x000f8496. CT's name. the first member of the class, or the first member at all for none.
    APawn* GetMember(UClass* Class) const;
    // 0x000f841c. CT's name. the first member with the movement role.
    APawn* GetMember(BYTE MovementRole) const;
    // 0x000f9eba, a jump to 0x000f9dfe. CT's name. the leader is member 0.
    INT CountAliveMembers(UBOOL bIncludeLeader) const;
    // 0x000f8903. CT's name. bAvailableOnly skips members whose controller is busy.
    APawn* GetClosestSquadMemberTo(const FVector& Location, APawn* Exclude, UBOOL bIncludeLeader, UBOOL bAvailableOnly, FLOAT MaxDist);
    // 0x000f9f29. CT's name. MaxDist is not used; the search is always 1e10 wide.
    APawn* GetClosestSquadMemberTo(APawn* Member, UBOOL bIncludeLeader, UBOOL bAvailableOnly, FLOAT MaxDist)
    {
        return GetClosestSquadMemberTo(Member->Location, Member, bIncludeLeader, bAvailableOnly, 1e10f);
    }
    // 0x000f8716. CT's name. whether a member at Location with a tether to Anchor of the priority stays in range.
    virtual UBOOL WithinTetherLimits(const FVector& Location, AActor* Anchor, FLOAT Priority);
    // 0x00202713 in CTSquadNative. CT's name.
    virtual UClass* DefaultStanceClass() { return nullptr; }
    // 0x000fa6c2. CT's name. false when the line would repeat one already queued or playing.
    UBOOL AddVoiceLine(APawn* Member, BYTE Cue, UObject* Subject, FLOAT TriggerInterval);
    // 0x000fa727. CT's name. as AddVoiceLine, dropped when not played within Timeout seconds.
    UBOOL AddVoiceLineWithTimeout(APawn* Member, BYTE Cue, UObject* Subject, FLOAT Timeout, FLOAT TriggerInterval);
    // 0x000fa506. CT's name. a negative Delay never times out.
    void AddVoiceLine(APawn* Member, USound* Sound, UObject* Subject, FLOAT Delay);
protected:
    // 0x000f85cd. CT's name.
    UBOOL IsRedundantCue(APawn* Member, BYTE Cue, UObject* Subject);
    // 0x000f9d66. CT's name. an unused banter for the cue that suits the member and the battle, picked by its likelihood.
    USoundBanter* FindBanter(APawn* Member, BYTE Cue);
    // 0x000fa61c. CT's name. queues every line of the banter, if all its speakers can talk.
    UBOOL AddBanter(USoundBanter* Banter, UObject* Subject);
    // 0x000fa58d. CT's name.
    void AddCueLine(APawn* Member, BYTE Cue, UObject* Subject, FLOAT TriggerInterval, FLOAT TimeMustPlayBy);
public:
