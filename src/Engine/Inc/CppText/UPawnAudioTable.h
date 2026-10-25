    // 0x000eba5b. CT's name. sets every cue's last play time to -10000.
    static void Reset();
    // 0x00431ec0. when each cue last played, for APawn::GetSoundFromCue.
    static FLOAT LastCueTimes[193];
