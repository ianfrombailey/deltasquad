    // 0x0020f649
    UStateObject* AddStateObject(UClass* Class);
    // 0x0020f6ad
    UStateScriptWrapper* AddWrapperStateObject(FName WrappedState);
    // 0x0020f6cb
    UStateObject* GetStateObject(UClass* Class, INT bCreate);
    // 0x0020f817
    UStateScriptWrapper* GetWrapperStateObject(FName WrappedState, INT bCreate);
    // 0x0020f873
    void SetScriptingPriority(FLOAT Priority);
    // 0x00200fcb. CT's name. also busy while it has a use for its time.
    UBOOL IsAvailable() const override { return AController::IsAvailable() && BestUtility < 1.f; }
    // 0x00206cde. CT's name. whether a path joins the bot's anchor to the pawn's.
    UBOOL CanPathTo(APawn* Other);
    // 0x0020f76d. CT's name. the bot switches to the state, made when bCreateIfNotFound, and keeps it for TimeLength
    // seconds.
    void ForceState(UClass* StateClass, UBOOL bCreateIfNotFound, FLOAT TimeLength);
    // 0x0020fa56. CT's name. kept for later unless it is handled at once.
    void ReceiveStimulus(UStimulus* Stimulus) override;
    // 0x002076e4. CT's name. the instigator's stimuli other than its death become ST_Invalid.
    void ClearStimuliFromInstigator(APawn* StimInstigator);
    // 0x0020ecb9. CT's name. true when the stimulus was handled.
    UBOOL ProcessStimulus(UStimulus* Stimulus);
