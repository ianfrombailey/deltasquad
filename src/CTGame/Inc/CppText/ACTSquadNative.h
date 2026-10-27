    // 0x0020569e. CT's name.
    void Update(FLOAT DeltaTime);
    // 0x00202713. CT's name.
    UClass* DefaultStanceClass() override;
    // 0x00203a1e. CT's name. plays the next queued voice line once the current one ends.
    void UpdateVoice(FLOAT DeltaTime);
    // 0x00204117. CT's name.
    virtual void AssignMovementRoles(UBOOL bForce);
    // 0x00204338. CT's name. bCommanded is a direct order; some stance types stand for the last commanded stance.
    void ChangeStance(UClass* NewStance, UBOOL bCommanded, AActor* Argument);
    // 0x00202597. CT's name. the member nearest an explosion calls it out, once per stimulus.
    void ReceiveStimulus(UStimulus* Stimulus) override;
    // 0x002031bf. CT's name. every member on a marker cancels it; the instigator calls it out once.
    void CancelAllMarkers(APawn* Instigator);
    // 0x002051d9. CT's name.
    void EngageTarget(AActor* Target);
    // 0x002051ec. CT's name. the squad secures the nav point nearest the location, or the nearest member refuses.
    UBOOL EngageLocation(const FVector& Location);
    // 0x00205094. CT's name. markers and orders are dropped and the squad forms up.
    void Recall(APawn* Instigator);
    // 0x002050d1. CT's name.
    void ToggleCautious();
    // 0x00202524. CT's name.
    void SetCommandedEnemy(APawn* Target) { CommandedEnemy = Target; }
    // 0x00204db5. CT's name. the member nearest the incapacitated pawn is sent to heal it.
    void ReviveOrder(APawn* Incapacitated);
    friend class UGOAL_HealOther;
protected:
    // 0x0020474c. CT's name. members still up call out the death, each with the next kind of line.
    void MemberKilled(APawn* Victim, AController* Killer, UClass* DamageType);
    // 0x0020374e. CT's name. the line for the first kind from Pass on that has a cue: the victim's ally-down cue,
    // the damage type's, then the killer's. a player member other than the leader says nothing.
    FSquadVoiceLine GetMemberKilledLine(INT& Pass, APawn* Member, APawn* Victim, AController* Killer, UClass* DamageType);
    // 0x0020325c. CT's name.
    ANavigationPoint* FindEngageLocation(const FVector& Location, FLOAT MaxDist);
    // 0x00202f72. CT's name. bots other than the leader replan an active tether state, else decide again.
    void ResetTethers();
    // 0x00202cd2. CT's name. the member's assignment with a goal of the class, about Subject unless none.
    INT FindAssignmentIndex(const APawn* Member, const UClass* GoalClass, const AActor* Subject, INT Start) const;
protected:
    // 0x00202d73. CT's name. true when every member is dead. a leader left incapacitated with nobody able to reach
    // them bleeds out.
    UBOOL CheckForSquadDeath();
    // 0x002034c7. CT's name. the battle flags, and the cues for battles starting and ending.
    void DetermineBattleStatus();
    // 0x00204aaf. CT's name.
    void PrepareObjective();
    // 0x002055b9. CT's name.
    void CheckGotoForCompletion(INT Index);
    // 0x00205596. CT's name.
    void CompleteGotoObjective(INT Index);
    // 0x0020535a. CT's name.
    void CompleteObjective(INT Index);
    // 0x00202b38. CT's name.
    void SetupNextGoto();
    // 0x00203848. CT's name.
    void SetupNextTrigger();
    // 0x00203997. CT's name. a member, the leader included, who is down and not being revived by the player.
    APawn* GetIncapacitatedMember() { return GetIncapacitatedMember(1); }
    // 0x00203946. name invented.
    APawn* GetIncapacitatedMember(UBOOL bIncludeLeader);
    // 0x00202c8d. CT's name.
    INT FindAssignmentIndex(UClass* GoalClass, AActor* Subject, INT Start) const;
    // 0x00202c46. CT's name.
    INT FindAssignmentIndexByOwner(UObject* Owner, APawn* Member, INT Start) const;
    // 0x00203d26. CT's name. bRemoveGoal also takes the goal off the member's squad state.
    void RemoveAssignment(INT Index, UBOOL bRemoveGoal);
    // 0x002040cb. CT's name.
    void RemoveAssignmentsByOwner(UObject* Owner, APawn* Member);
    // 0x0020499e. CT's name.
    FSquadAssignment& AddAssignment(APawn* Member, UGoalObject* Goal, UObject* Owner, UClass* StateClass, UBOOL bParallelGoal);
    // 0x00204a2d. CT's name. null when the member is not a bot.
    UGoalObject* AddSquadGoal(APawn* Member, FLOAT Utility, UGoalObject* Goal, UObject* Owner, UBOOL bParallelGoal, UBOOL bByUtility);
    // 0x00202957. CT's name. moves Marker (the rally actor by default) to the point, or hides it for none.
    void SetRallyLocation(ANavigationPoint* Point, UBOOL bHidden, AActor* Marker);
    // 0x002029d6. CT's name.
    void SetupSDIcon(INT Index, AActor* Marker);
    // 0x00202ab5. CT's name.
    void SetupSearchAndDestroyIcon();
    // 0x0020341b. CT's name.
    void SetupTethers(USquadStance* Params);
    // 0x00203347. CT's name.
    void SetupMemberTether(APawn* Member, USquadStance* Params);
    // 0x002039a5. CT's name. drops the voice lines about a stance.
    void PurgeStanceOrderLines();
public:
    // 0x0020432a
    void RemoveAssignmentsByOwnerAll(UObject* Owner) { RemoveAssignmentsByOwner(Owner, nullptr); }
    // 0x002054a4. CT's name, a virtual of ASquad (slot 0x200). the member's hud icon and action text: from its
    // current goal, its state, or else the hud stance.
    void UpdateSquadActionInfo(APawn* Member);
    // 0x0020483b. CT's name. a finished marker goal counts its participant out; the last one done completes the
    // marker. a failed leader order gets a refusal line.
    void GoalDeletionCallback(UGoalObject* Goal);
