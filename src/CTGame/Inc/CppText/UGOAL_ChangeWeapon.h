    UGOAL_ChangeWeapon() = default;
    // 0x00220957
    explicit UGOAL_ChangeWeapon(AWeapon* InWeapon) { Weapon = InWeapon; }
    // 0x00226dcc
    explicit UGOAL_ChangeWeapon(INT InWeaponSlot) { WeaponSlot = InWeaponSlot; Weapon = nullptr; }
    // 0x00210a4c. the weapon in the slot, holstering the current one first.
    void OnActivate() override;
    // 0x00210a15
    BYTE UpdateSelf(FLOAT DeltaTime) override;
