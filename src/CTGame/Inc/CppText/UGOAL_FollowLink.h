    UGOAL_FollowLink() = default;
    // 0x0021253e
    UGOAL_FollowLink(UReachSpec* InLink, UBOOL bInLastLink)
    {
        Link = InLink;
        bLastLink = bInLastLink;
        Destination = InLink->End->Location;
    }
    // 0x001ffcc0. the link's end.
    AActor* GetSubject() const override;
    // 0x0021257b
    void DebugDraw(class FLineBatcher& Batcher) override;
    // 0x00212ab7. restores cheated collision, then forgets the link.
    void Deactivate() override;
    // 0x00212690. turns if it needs to, starts the move, adds a jump, and decides on crouching.
    void OnActivate() override;
    // 0x00212b90. keeps moving; a stuck pawn cheats its collision or teleports if its flags allow.
    BYTE UpdateSelf(FLOAT DeltaTime) override;
