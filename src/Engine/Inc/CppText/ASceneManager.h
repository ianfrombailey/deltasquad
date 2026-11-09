    // 0x000318a9
    ASceneManager();
    // 0x000fb178. CT's name. the sum of the actions' durations.
    FLOAT GetTotalSceneTime();
    // 0x000fb0bf. CT's name unknown; the action playing at this point of the scene.
    UMatAction* GetActionFromPct(FLOAT InScenePct);
    // 0x000fb0fd
    FLOAT GetActionPctFromScenePct(FLOAT InScenePct);
    // 0x000fb1e9
    FVector GetLocation(TArray<FVector>& InSamples, FLOAT InScenePct);
    // 0x000fb302
    void ChangeOrientation(FOrientation InOrientation);
    // 0x000fb81f
    FRotator GetRotation(TArray<FVector>& InSamples, FLOAT InScenePct, const FVector& InViewerLocation,
        const FRotator& InViewerRotation, UMatAction* InAction, UBOOL bIsRuntime);
    // 0x000fb7aa
    void eventSceneStarted();
    // 0x000fb7c0
    void eventSceneEnded();
    // 0x000fbe8c
    void RefreshSceneTimes();
    // 0x000fbe11
    void SceneEnded();
    // 0x000fc11a
    void SceneStarted();
    // 0x000fc032
    void PreparePath();
    // 0x000fc1f7
    void UpdateViewerFromPct(FLOAT InScenePct);
    // 0x000fc10a
    void PostEditChange() override;
    // 0x000fc1e7
    void PostBeginPlay() override;
    // 0x000fc5fc
    UBOOL Tick(FLOAT DeltaTime, ELevelTick TickType) override;
    // 0x000fb7d6
    void CheckForErrors() override;
