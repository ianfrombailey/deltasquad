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
