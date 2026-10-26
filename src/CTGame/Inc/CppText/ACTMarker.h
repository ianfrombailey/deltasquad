    // 0x00201f7a. CT's name. the member's bot also drops its marker state priority and reserved node.
    void RemoveParticipant(INT Index) override;
    // 0x0020241f. CT's name. the squad reassigns movement roles afterwards.
    UBOOL FinishMarker() override;
    // 0x00201e9a. CT's name. finishes an active marker and disables it.
    void MakeObsolete();
