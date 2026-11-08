    // 0x000a3f0b
    UGlobalTempObjects() { AddToRoot(); }

    // the static object pointers AddGlobalObject registers
    TArray<UObject**> GlobalObjects;

    // 0x00034bd9
    void AddGlobalObject(UObject** Object) { GlobalObjects.AddItem(Object); }
