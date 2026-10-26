    // 0x002065dc. CT's name. played by the audio subsystem, so a server without one hears nothing.
    void PlayFootstepSound(BYTE SurfaceType, BYTE FootstepType, USound* DefaultSound) override;
    // 0x00206617. CT's name.
    void PlayOwnedFootstepSound(BYTE SurfaceType, BYTE FootstepType, USound* DefaultSound) override;
    // 0x00206518. CT's name. the footstep info's sound for the surface and footstep type, else DefaultSound.
    USound* DetermineFootstepSound(BYTE SurfaceType, BYTE FootstepType, USound* DefaultSound) const;
