    // the controller's view settings, kept while the level is swapped out (RememberActors)
    FLOAT SavedOrthoZoom;
    FLOAT SavedFovAngle;
    INT   SavedShowFlags;
    INT   SavedRendMap;
    INT   SavedMisc1;
    INT   SavedMisc2;

    // slot 0xc0, pure on the base viewport; the platform viewport supplies it
    virtual const TCHAR* GetLocalizedKeyName(BYTE Key) = 0;

    INT NoHUDArms;              // 0x154
    // a client travel waiting for the next tick
    BYTE TravelType;            // 0x160
    FString TravelURL;          // 0x164
    UBOOL bTravelItems;         // 0x16c
