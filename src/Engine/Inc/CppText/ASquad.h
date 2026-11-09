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
public:
    // 0x000f88c6. 0 for a pawn outside the squad.
    INT GetMovementRole(const APawn* Member) const;
    // 0x000f92d9. CT's name. steers Dir around squad members in the way; true when a side step was taken.
    UBOOL AdjustVelocityForSquad(APawn* P, FVector& Dir, const FLOAT& Speed);
    // 0x000f8828. CT's name. -1 for a pawn outside the squad.
    INT GetMemberIndex(const APawn* Member) const;
    // 0x000f8858. CT's name.
    void AssignMemberIcon(APawn* Member, INT IconX, INT IconY);
    // 0x000f8703. CT's name. the default object of the stance the hud shows.
    USquadStance* GetHUDStanceParams() const;
    // 0x000f8657. CT's name. queued lines about the subject expire at once.
    void RemoveVoiceLinesRegardingSubject(UObject* Subject);
    // 0x000f8e12. CT's name. where the member walks relative to the leader, by its movement role.
    FVector GetFormationOffset(APawn* Member, APawn* Leader);
    // 0x000fa168. CT's name. members cannot die outright.
    void AddToSquad(APawn* Member);
    // 0x000fa209. CT's name. the pawn's squad, else it joins the nearest one with a friendly leader.
    static ASquad* AssignToSquad(APawn* P);
    // empty in the engine; slot 0x200. CT's name.
    virtual void UpdateSquadActionInfo(APawn* Member) {}
    // empty in the engine; slot 0x204. CT's name.
    virtual void AssignMovementRoles(UBOOL bForce) {}
    // 0x000fa12f, slot 0x148. the squad joins the list AssignToSquad searches.
    void PostBeginPlay() override;
    // 0x000fa10d
    void Destroy() override;
    // 0x000f89ed. CT's name. the nearest member, the leader only when bIncludeLeader, with a sound for the cue.
    APawn* GetClosestMemberWithCue(const FVector& Location, BYTE Cue, APawn* Exclude, UBOOL bIncludeLeader, UBOOL bAvailableOnly, FLOAT MaxDist);
    // slot 0x1f4, empty in the engine. CT's name.
    virtual void InitiateMarker(ASquadMarker* Marker, APawn* Instigator) {}
    // 0x000f9bf7. whether a member other than Ignore has its line of fire crossed by the line.
    UBOOL LineCrossesMemberFire(const FVector& Start, const FVector& End, APawn* Ignore);
    // slot 0x1ec, 1 in the engine. CT's name.
    virtual BYTE AssignStackingRole(APawn* Member) { return 1; }
    // empty in the engine; slots 0x1e0, 0x1e4, 0x1e8, 0x1f0 and 0x1fc. CT's names.
    virtual void IncapMaintainOrders(APawn* Member) {}
    virtual void IncapReviveSquadLeader(APawn* Member) {}
    virtual void PlayerWentBerserk(APawn* Member) {}
    virtual void MakeFreeAgent(APawn* Member) {}
    virtual void AssignStanceIcon(APawn* Member) {}
    // 0x000f9e5d, slot 0x1f8. CT's name.
    virtual void RemoveFromSquad(APawn* Member);
    // slot 0x20c, none in the engine. CT's name.
    virtual AActor* GetFutureObjective() { return nullptr; }
    // slot 0x210, empty in the engine. CT's name.
    virtual void RemoveAssignmentsByMember(APawn* Member) {}
    // 0x000fa79b. CT's name. the member nearest the killer remarks on it; the leader's own kills use the damage type's line.
    void EnemyKilled(APawn* Victim, AController* Killer, UClass* DamageType);
    // 0x000fa916. CT's name.
    void PlayerShootingGhosts(APawn* Shooter);
    // 0x000f8aed. CT's name. the nearest member the point is inside the peripheral vision of.
    APawn* GetClosestMemberWithViewOf(const FVector& Point, APawn* Exclude, UBOOL bIncludeLeader, UBOOL bAvailableOnly, FLOAT MaxDist);
    // 0x000f8889 (name invented).
    BYTE GetCombatRole(const APawn* Member) const;
    // 0x000f879f (name invented). no member within 768 units of Point.
    UBOOL IsClearOfPoint(const FVector& Point) const;
    // 0x000f8459 (name invented).
    APawn* GetMemberWithCombatRole(BYTE Role) const;
