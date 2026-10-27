    // 0x00201f7a. CT's name. the member's bot also drops its marker state priority and reserved node.
    void RemoveParticipant(INT Index) override;
    // 0x0020241f. CT's name. the squad reassigns movement roles afterwards.
    UBOOL FinishMarker() override;
    // 0x00201e9a. CT's name. finishes an active marker and disables it.
    void MakeObsolete();
    // 0x00202366. CT's name, a virtual of ASquadMarker (slot 0x208). the leader's death ends the marker; anyone else
    // just drops out of it.
    virtual void MemberKilled(APawn* Victim, AController* Killer, UClass* DamageType);
    // 0x002020d2. CT's name, a virtual of ASquadMarker (slot 0x200). the squad goes back to its previous order.
    virtual UBOOL CancelMarker(APawn* Instigator);
    // 0x00202024. CT's name (slot 0x218).
    virtual UBOOL FailMarker(APawn* Instigator);
    // 0x00201fc7. CT's name, a virtual of ASquadMarker (slot 0x210). participants stop dodging and fighting and
    // look where they are going.
    virtual void UnderwayCallback();
    // ASquadMarker::OnCancel (slot 0x204), empty in the engine. not in the port's ASquadMarker yet.
    virtual void OnCancel(APawn* Instigator) {}
    // ASquadMarker::CompleteMarker 0x000f82dc (slot 0x1f8). not in the port's ASquadMarker yet.
    virtual void CompleteMarker();
    // ASquadMarker slot 0x214, empty here (CT's name). CTMarkers overrides it.
    virtual void ParticipantResume(APawn* Member, UGoalObject* Goal) {}
    // ASquadMarker slot 0x1e0 (name invented), 0x00032743 returns true: whether finishing the current stage
    // completes the marker.
    virtual UBOOL IsLastStage() { return 1; }
