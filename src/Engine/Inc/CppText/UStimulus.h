    // how far and how loud each stimulus type is, and how it is handled (CT's names)
    struct StimulusParams
    {
        INT     Group;
        FLOAT   Volume;
        // full volume within Range, fading out to MaxRange
        FLOAT   Range;
        FLOAT   MaxRange;
        // Priority() picks one of the two
        FLOAT   Unknown10;
        FLOAT   Unknown14;
        FColor  DebugColor;
        FString DebugString;
        // SF_ flags
        INT     Flags;
    };
    // 0x00431a70, filled by 0x002cc4d7. one per EStimulusType.
    static StimulusParams Params[27];

    UStimulus() {}
    // 0x000ebc6f
    UStimulus(BYTE InType, const FVector& InLocation, APawn* InInstigator, AActor* InSubject, INT InTeamIndex);
    // 0x000c5061. CT's name. every controller with a pawn, other than the instigator's, that can hear it receives it.
    void PostToWorld();
    // 0x000c5015. CT's name.
    void PostToIndividual(AActor* Actor);
    // 0x00206fca (a CTGame copy). CT's name. the pawn's team is at war with the stimulus's.
    UBOOL IsHostile(APawn* Pawn) const;
    // CT's names
    INT Group() const { return Params[StimType].Group; }
    INT Flags() const { return Params[StimType].Flags; }
