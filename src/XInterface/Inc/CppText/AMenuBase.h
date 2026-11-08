    // 0x002432bb
    void CloseMenu();
    // 0x002433f3
    void OverlayMenu(AMenu* NewMenu, const FString& Args);
    // 0x0024352e
    void GotoMenu(AMenu* NewMenu, const FString& Args);
    // 0x002436e7
    void CallMenu(AMenu* NewMenu, const FString& Args);
    // 0x00243223. Volume and Pitch are unused.
    void PlaySound(USound* Sound, FLOAT Volume, FLOAT Pitch);

    // 0x00243111
    void eventTransferTransientElements(AMenu* M)
    {
        static FName NAME_TransferTransientElements(TEXT("TransferTransientElements"), FNAME_Intrinsic);
        struct { AMenu* M; } Parms{M};
        ProcessEvent(FindFunctionChecked(NAME_TransferTransientElements), &Parms);
    }
    // 0x002431cf
    void eventStopBackgroundMovie()
    {
        static FName NAME_StopBackgroundMovie(TEXT("StopBackgroundMovie"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_StopBackgroundMovie), NULL);
    }
    // 0x0023c1cc. the xbox uses the global name table entry for Init.
    void eventInit(const FString& InArgs)
    {
        static FName NAME_Init(TEXT("Init"), FNAME_Intrinsic);
        struct { FString Args; } Parms{InArgs};
        ProcessEvent(FindFunctionChecked(NAME_Init), &Parms);
    }

    // 0x0023e1e4. whether the property's struct is or derives from the named one.
    static UBOOL IsMenuClass(const UStructProperty* Prop, FName StructName);
    // 0x0023eec5
    UBOOL IsMenuClass(const FMenuWidgetBase* Widget, FName StructName) const;
    // 0x0023e843. Prop when Data is Widget, else the struct property inside Data that holds it.
    static UStructProperty* FindStructProperty(UStructProperty* Prop, void* Data, const FMenuWidgetBase* Widget);
    // 0x0023ea9e
    UStructProperty* FindStructProperty(const FMenuWidgetBase* Widget) const;
    // 0x0023eb70
    static UBOOL ContainsWidget(UStructProperty* Prop, void* Data, const FMenuWidgetBase* Widget);
    // 0x0023edd2. the top level widget of this menu holding Widget.
    FMenuWidgetBase* FindContainingWidget(const FMenuWidgetBase* Widget) const;
    // 0x0023e60e
    FMenuWidgetBase* FindWidget(FName WidgetName) const;
    // 0x0023e6f9
    static UProperty* FindSubProp(UStructProperty* Prop, FName PropName);
    // 0x0023ffe8. the named callback, else the event named by the property name and the event.
    UFunction* FindCallback(FName Callback, FName EventName, FName PropName);
    // 0x002400a7
    UBOOL DispatchCallback(FName Callback, FName EventName, FName PropName, INT ContextID);
    // 0x002400de
    void DeSelectCheckbox(FMenuCheckBox* CheckBox, FName PropName, const FMenuCheckBox* Selected);
    // 0x00240132
    void DeSelectCheckboxes(UStruct* Struct, BYTE* Data, FMenuCheckBox* Selected);
    // 0x002400a7 as well; the xbox folds this into the INT version
    UBOOL DispatchCallback(FName Callback, FName EventName, FName PropName, FName Parm);

    // 0x0023f270
    FString RetrieveLocalizedKeyName(INT Key);
    // 0x00240d86
    void SetMousePos(INT X, INT Y);
    // 0x0024160c
    void FocusOnWidget(FMenuActiveWidget* Widget, UStructProperty* Prop, UBOOL bMoveMouse);
    // 0x00241894. the first widget the controller can reach.
    void FocusOnSomething();
    // 0x002405b7
    void FocusOnNextWidget(UStruct* Struct, BYTE* Data,
        FMenuActiveWidget* (*Compare)(FMenuActiveWidget*, FMenuActiveWidget*, FMenuActiveWidget*),
        FMenuActiveWidget* Current, FMenuActiveWidget*& Best, UStructProperty*& BestProp, FMenuCheckBox*& BestCheck);
    // 0x00241a21. tries Compare first, then walks Fallback as far as it goes.
    void FocusOnNextWidget(FMenuActiveWidget* (*Compare)(FMenuActiveWidget*, FMenuActiveWidget*, FMenuActiveWidget*),
        FMenuActiveWidget* (*Fallback)(FMenuActiveWidget*, FMenuActiveWidget*, FMenuActiveWidget*));
    // 0x002415bc
    void OnBlur(FMenuEditBox* EditBox, FName PropName);
    // 0x00240efc
    void OnBlur(FMenuBindingBox* BindingBox, FName PropName);
    // 0x00240f91
    void OnFocus(FMenuEditBox* EditBox, FName PropName);
    // 0x002403a5
    void OnFocus(FMenuBindingBox* BindingBox, FName PropName);
    // 0x00240d46
    void SelectWidget(FMenuBindingBox* BindingBox, FName PropName);

    // 0x0023fb65
    void eventOnFocusChange()
    {
        static FName NAME_OnFocusChange(TEXT("OnFocusChange"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_OnFocusChange), NULL);
    }
    // 0x0023fbb9
    void eventOnSelectionChange()
    {
        static FName NAME_OnSelectionChange(TEXT("OnSelectionChange"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_OnSelectionChange), NULL);
    }
    // 0x00240258
    void SelectWidget(FMenuCheckBox* CheckBox, FName PropName);
    // 0x00240301
    void SelectWidget(FMenuScrollBar* ScrollBar, FName PropName);
    // 0x00240363
    void SelectWidget(FMenuButtonEnum* ButtonEnum, FName PropName);
    // 0x0024234d. opens the virtual keyboard over this menu.
    void SelectWidget(FMenuEditBox* EditBox, FName PropName);
    // 0x00242471
    void SelectWidget(FMenuActiveWidget* Widget, UStructProperty* Prop);
    // 0x00240b1d. a scroll area that holds the scroll focus, else the one under X, Y.
    UBOOL FindActiveScrollArea(FLOAT X, FLOAT Y, FMenuScrollArea*& Area, FName& PropName, UBOOL bClick);
    // 0x002425c8
    void FocusOnNothing();
    // 0x00240e91
    UBOOL DispatchCallback(FName Callback, FName EventName, FName PropName, const FString& Parm);
    // 0x0024081b. the input system's name for the key.
    FString GetKeyName(BYTE Key);
    // 0x002408d2. the alias bound to the named key.
    FString GetKeyAlias(const TCHAR* KeyName);
    // 0x00240987. unbinds every key bound to Alias, then binds KeyName to it.
    void BindKey(const TCHAR* KeyName, const TCHAR* Alias);
    // 0x002411e0. clears the other binding boxes that used the same key.
    void UpdateBindingBoxes(FMenuBindingBox* Changed);
    // 0x00240fb1. types a character into the edit box.
    UBOOL HandleInputKey(FMenuEditBox* EditBox, FName PropName, BYTE Key);
    // 0x0024261a
    UBOOL HandleInputKeyRaw(FMenuScrollArea* Area, FName PropName, BYTE Key);
    // 0x002421e5
    UBOOL HandleInputKeyRaw(FMenuEditBox* EditBox, FName PropName, BYTE Key);
    // 0x00241349. binds the pressed key to the box's alias.
    UBOOL HandleInputKeyRaw(FMenuBindingBox* BindingBox, FName PropName, BYTE Key);
    // 0x0023d6a4. copies the template over the visible items and places them between the list's two corners.
    void LayoutMenuStringList(FMenuStringList* List);
    // 0x0023e206
    void Spawned() override;
    // 0x00243cb5. hides locked widgets once there is an entry level.
    void CheckLocked();
    // 0x00243da2. hides the widgets meant for the other platform.
    void CheckPlatform();
    // 0x002403d8. takes auto focus from the first widget whose defaults have bHasFocus.
    void CheckForAutoFocus();
    // 0x002441af
    void InterpolateDefaultProperties();
    // 0x002442f6
    void FillDownDefaultProperties();
    // 0x0024465f
    void FillAcrossDefaultProperties();
    // 0x00244a56
    void CopyMenuDefaultProperties();
    // 0x00244ee9
    void FillInDefaultProperties();
    // 0x00243c0f. whether the property is a widget or holds one somewhere inside.
    static UBOOL ContainsMenuClass(UStructProperty* Prop);
    // 0x00243a38. copies Src into the parts of Dest still zero, leaving the per-widget state alone.
    static void CopyDefaultProperties(UProperty* Prop, BYTE* Dest, BYTE* Src);
    // 0x002441b9. every element of a widget array starts as a copy of the first.
    void FillDownDefaultProperties(UStruct* Struct, BYTE* Data);
    // 0x00244015. spaces the PosX and PosY of a widget array's visible elements out between the given ones.
    void InterpolateDefaultProperties(UStruct* Struct, BYTE* Data);
    // 0x00243e70
    void InterpolateDefaultProperties(UProperty* Prop, INT Index, INT Count, BYTE* Value, BYTE* First, BYTE* Second, BYTE* Last);
    // 0x00244300. the focused and selected looks start as copies of the blurred ones.
    void FillAcrossDefaultProperties(UProperty* Prop, BYTE* Data);
    // 0x002446e8. fills a widget from its Style template, then from the menu's default widget of its kind.
    void CopyMenuDefaultProperties(UProperty* Prop, BYTE* Data);
    // 0x00244d65
    void FillInDefaultProperties(UProperty* Prop, BYTE* Data);
    // 0x002439a9
    static void FillInDefaultProperties(FMenuSprite* Sprite);
    // 0x002438c9
    static void FillInDefaultProperties(FMenuText* Text);
    // 0x00243939
    static void FillInDefaultProperties(FMenuDecoText* DecoText);
    // 0x00243891. a background left all zero is hidden.
    static void FillInDefaultProperties(FMenuButton* Button);
    // 0x00244c0f. shows the first key bound to the box's alias, trying the common keys first.
    void FillInDefaultProperties(FMenuBindingBox* BindingBox);
    // 0x00244adf
    UBOOL FillInBinding(FMenuBindingBox* BindingBox, BYTE Key);
    // 0x0023f6e6. fades, key repeat, help text and the animated widgets.
    UBOOL Tick(FLOAT DeltaTime, ELevelTick TickType) override;
    // 0x0023f527
    void TickHelpText(FLOAT DeltaTime);
    // 0x0023f2e4. blinks the cursor.
    static void Tick(FMenuEditBox* EditBox, FLOAT DeltaTime);
    // 0x0023f3da. types the text out a character at a time.
    static void Tick(FMenuDecoText* DecoText, FLOAT DeltaTime);
    // 0x0023f339
    void Tick(FMenuMovie* Movie, FLOAT DeltaTime);
    // 0x0023b9e1. sizes and places the thumb for a scroll fraction between 0 and 1.
    void LayoutMenuScrollBar(FMenuScrollBar* ScrollBar, FLOAT Fraction);
    // 0x0023bbca
    void LayoutMenuScrollBar(FMenuScrollBar* ScrollBar);
    // 0x0023bc7a
    void LayoutMenuScrollBarEx(FMenuScrollBar* ScrollBar, FMenuActiveWidget* PageUpArea, FMenuActiveWidget* PageDownArea);
    // 0x0023a51a. the page up and page down areas cover the track on either side of the thumb.
    static void UpdatePageUpDownAreas(FMenuScrollBar* ScrollBar);
    // 0x0023e758. destroys the actors the menu's MenuActor widgets spawned.
    void PostScriptDestroyed() override;
    // 0x00242e90. moves X and Y from the pivot named by DrawPivot to the top left corner.
    static void CalcPivotCoords(BYTE DrawPivot, FLOAT& X, FLOAT& Y, FLOAT W, FLOAT H);
