    UEngine*            Engine;
    TArray<UViewport*>  Viewports;

    // config, from System.ini's [Engine.Client]
    UBOOL CaptureMouse;
    UBOOL ScreenFlashes;
    UBOOL NoLighting;
    UBOOL Decals;
    UBOOL NoDynamicLights;
    UBOOL NoFractalAnim;
    UBOOL Coronas;
    UBOOL DecoLayers;
    UBOOL Projectors;
    UBOOL ReportDynamicUploads;
    UBOOL Shadows;
    UBOOL FrameFXDisabled;
    UBOOL NoHUD;
    UBOOL NoDistort;
    UBOOL BlurEnabled;
    BYTE  BloomQuality;
    BYTE  BumpmappingQuality;
    INT   Bloom;
    INT   BloomFilter;
    INT   FilmGrain;
    INT   LightOpt;
    INT   LightEnvFlag;
    INT   HWCull;
    INT   ShadowsPerFrame;
    INT   ShadowLength;
    INT   X;
    INT   Y;
    INT   Z;
    INT   WindowedViewportX;
    INT   WindowedViewportY;
    INT   FullscreenViewportX;
    INT   FullscreenViewportY;
    INT   UnknownB0;
    FLOAT Gamma;
    // an ETextureDetail per texture LOD set; LODSET_None (0) has no config key. 4 bytes each, as on the xbox,
    // whose byte properties write the low byte.
    INT   TextureLODSet[8];
    FLOAT MinDesiredFrameRate;
    INT   UnknownDC;
    INT   DropLODBy;
    INT   FSAA;
    FLOAT TacticalModeIntensity;   // 0xe8, passed on by the player controller
    UEnum* TextureDetailEnum;
    INT   UnknownF0;

    // 0x0007c3c1
    void StaticConstructor();
    // 0x0007c29b. the detail setting for LODSet, with the middle of ETextureDetail as zero.
    INT GetTextureLODBias(BYTE LODSet);
