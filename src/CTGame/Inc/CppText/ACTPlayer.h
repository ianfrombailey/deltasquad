    // 0x00205b47. CT's name. what the crosshair is on, as an ETargetType: the actor traced along the view, else the
    // targeted hud icon. sets Target, TargetMarker, HitLocation and HitNormal.
    BYTE SelectTargetType();
    // 0x00206640. whether the line crosses the player's aim while the player fires or has a valid enemy in front.
    UBOOL CrossesLineOfFire(const FVector& Start, const FVector& End) override;
