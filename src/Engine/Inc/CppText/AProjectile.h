    // 0x00032743
    UBOOL IsAProjectile() override { return 1; }
    // 0x001106bf. CT's name. keeps the velocity no faster than MaxSpeed.
    void BoundProjectileVelocity() override;
    // 0x00112ff9. CT's name. a projectile set to switch drops its collision size on hitting something that does not
    // block zero extent traces, or a static mesh wanting exact projectile collision.
    UBOOL ShrinkCollision(AActor* HitActor) override;
