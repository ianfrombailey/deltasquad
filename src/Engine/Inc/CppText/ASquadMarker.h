    // 0x000f9fa8. drops the anchor's empty nav points, then checks it has one for each locator.
    UBOOL IsSetUpProperly();
    // 0x000cbc68
    BYTE eventCurrentMarkerAction()
    {
        static FName NAME_CurrentMarkerAction(TEXT("CurrentMarkerAction"), FNAME_Intrinsic);
        struct { BYTE ReturnValue; } Parms{0};
        ProcessEvent(FindFunctionChecked(NAME_CurrentMarkerAction), &Parms);
        return Parms.ReturnValue;
    }
    // 0x00202626
    UBOOL eventExecuteMarker(APawn* Instigator)
    {
        static FName NAME_ExecuteMarker(TEXT("ExecuteMarker"), FNAME_Intrinsic);
        struct { APawn* Instigator; UBOOL ReturnValue; } Parms{Instigator, 0};
        ProcessEvent(FindFunctionChecked(NAME_ExecuteMarker), &Parms);
        return Parms.ReturnValue;
    }
    // 0x000f8266. CT's name. the member's marker is cleared and it blocks actors again.
    virtual void RemoveParticipant(INT Index);
    // 0x000f8289. CT's name. deactivates the marker and lets every participant go.
    virtual UBOOL FinishMarker();
