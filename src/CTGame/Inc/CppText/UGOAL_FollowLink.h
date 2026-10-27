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
