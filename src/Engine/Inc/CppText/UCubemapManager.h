    // names invented. picks the environment cubemaps for the actor being drawn. GCubemapManager is the one instance.
    DWORD    Unknown28;          // 0x28, bit 0 set by Reset
    AActor*  CurrentActor;       // 0x2c, the actor being drawn
    FLOAT    Unknown30;          // 0x30
    FVector  ViewLocation;       // 0x34
    FRotator ViewRotation;       // 0x40
    UObject* StaticEnvmaps[5];   // 0x4c, textures: diffuse, then specular matte, dull, polished and shiny

    // 0x000b179e
    UCubemapManager() { Reset(); }

    // UObject interface
    // 0x000b125e
    void Destroy() override;

    // 0x000b170b. back to the static cubemaps, on construction and each map load.
    void Reset();
    // 0x000b1224. clears GCubemapManager.
    void Release();
    // 0x000b122c. walks the owner chain without using it.
    void SetActor(AActor* Actor, INT Unused);
    // 0x000b126b. name invented. the cubemap for a pass, and the matrix that aims it along the actor's light.
    UObject* GetEnvmap(INT Pass, UShader* Shader, FMatrix** Transform, BYTE* bHasTransform);
    // 0x000b1243
    void SetView(const FVector& Location, const FRotator& Rotation);
