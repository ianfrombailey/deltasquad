// the pc graphics options in the main menu's style: the pause menu's graphics tab without what the port's video
// options own (resolution, vsync, fsaa). brightness shows as you change it; the rest applies on accept. the quality
// presets are the pc game's own, read from its ini (VideoSettings and the GraphicsQuality sections).
class CTGraphicsOptionsMenu extends MenuTemplateTitledBXA
    transient;

const NUM_OPTIONS = 9;
const NUM_PRESETS = 5;
const CUSTOM = 5;

const QUALITY_OPTION = 0;
const BRIGHTNESS_OPTION = 1;
const TEXTURE_OPTION = 2;
const CHARACTER_OPTION = 3;
const BUMP_OPTION = 4;
const BLUR_OPTION = 5;
const BLOOM_OPTION = 6;
const PROJECTORS_OPTION = 7;
const SHADOWS_OPTION = 8;

var() MenuText Label;
var() MenuText OptionLabels[9];
var() MenuButtonEnum Options[9];
var() MenuButtonSprite OptionLeftArrows[9];
var() MenuButtonSprite OptionRightArrows[9];
var() int PreviousSettings[9];
var() string PresetKeys[5];
var() string ApplySettingsConfirm;

simulated function Init(string Args)
{
    super.Init(Args);
    Refresh();
    HideAButton(1);
}

simulated function HandleInputBack()
{
    OnBButton();
}

simulated function bool HandleInputGamePad(string ButtonName)
{
    if (ButtonName ~= "A")
    {
        OnAButton();
        return true;
    }
    return super.HandleInputGamePad(ButtonName);
}

simulated function bool MenuClosed(Menu closingMenu)
{
    local MenuQuestionYesNo QuestionMenu;

    QuestionMenu = MenuQuestionYesNo(closingMenu);
    if (QuestionMenu != none)
    {
        if (QuestionMenu.bSelectedYes)
            Apply();
        else
            GetPlayerOwner().SetNormalizedGamma(float(PreviousSettings[BRIGHTNESS_OPTION]) / 10.0);
        CloseMenu();
        return true;
    }
    return false;
}

simulated function OnBButton()
{
    if (ChangedOptions())
        OverlayMenuClass("XInterface.MenuQuestionYesNo", MakeQuotedString(ApplySettingsConfirm));
    else
        CloseMenu();
}

simulated function OnAButton()
{
    if (AButtonIcon.bHidden != 1)
        Apply();
}

// restore defaults: the preset the pc game recommends
simulated function OnXButton()
{
    local string ConfigKey;
    local int I;

    if (!GetPlayerOwner().GetConfigValue("VideoSettings", "DefaultConfig", ConfigKey))
        return;
    for (I = 0; I < NUM_PRESETS; I++)
    {
        if (PresetKeys[I] ~= ConfigKey)
        {
            Options[QUALITY_OPTION].Current = I;
            LoadPreset(I);
        }
    }
    UpdateAButton();
}

simulated function Apply()
{
    local int I;
    local bool bTextures;

    bTextures = Options[TEXTURE_OPTION].Current != PreviousSettings[TEXTURE_OPTION];
    if (Options[TEXTURE_OPTION].Current != CUSTOM)
        UseTextureDetailPreset(PresetKeys[Options[TEXTURE_OPTION].Current]);
    GetPlayerOwner().SetNormalizedGamma(float(Options[BRIGHTNESS_OPTION].Current) / 10.0);
    GetPlayerOwner().SetCharacterLODLevel(2 - Options[CHARACTER_OPTION].Current);
    GetPlayerOwner().SetBumpmappingQuality(Options[BUMP_OPTION].Current);
    GetPlayerOwner().EnableBlur(Options[BLUR_OPTION].Current == 0);
    GetPlayerOwner().SetBloomQuality(Options[BLOOM_OPTION].Current);
    GetPlayerOwner().EnableProjectors(Options[PROJECTORS_OPTION].Current == 0);
    GetPlayerOwner().EnableShadows(Options[PROJECTORS_OPTION].Current == 0 && Options[SHADOWS_OPTION].Current == 0);
    GetPlayerOwner().SaveClientConfig();
    // the textures already loaded keep their old detail until the caches let them go
    if (bTextures)
        ConsoleCommand("FLUSH");
    for (I = 0; I < NUM_OPTIONS; I++)
        PreviousSettings[I] = Options[I].Current;
    HideAButton(1);
}

simulated function bool ChangedOptions()
{
    local int I;

    for (I = 0; I < NUM_OPTIONS; I++)
    {
        if (PreviousSettings[I] != Options[I].Current)
            return true;
    }
    return false;
}

simulated function UpdateAButton()
{
    if (ChangedOptions())
        HideAButton(0);
    else
        HideAButton(1);
}

simulated function OnRight()
{
    local int I;

    for (I = 0; I < NUM_OPTIONS; I++)
    {
        if (Options[I].bHasFocus != 0 || OptionLeftArrows[I].bHasFocus != 0 || OptionRightArrows[I].bHasFocus != 0)
        {
            ChangeOption(I, 1);
            return;
        }
    }
}

simulated function OnLeft()
{
    local int I;

    for (I = 0; I < NUM_OPTIONS; I++)
    {
        if (Options[I].bHasFocus != 0 || OptionLeftArrows[I].bHasFocus != 0 || OptionRightArrows[I].bHasFocus != 0)
        {
            ChangeOption(I, -1);
            return;
        }
    }
}

simulated function ChangeOption(int I, int Delta)
{
    local int NewItem;

    if (Options[I].bDisabled != 0)
        return;
    NewItem = Options[I].Current + Delta;
    if (NewItem >= Options[I].Items.Length)
        NewItem = 0;
    else if (NewItem < 0)
        NewItem = Options[I].Items.Length - 1;
    // custom is what the other rows add up to, not something to pick
    if ((I == QUALITY_OPTION || I == TEXTURE_OPTION) && NewItem == CUSTOM)
    {
        if (Delta < 0)
            NewItem = CUSTOM - 1;
        else
            NewItem = 0;
    }
    Options[I].Current = NewItem;

    if (I == QUALITY_OPTION)
        LoadPreset(NewItem);
    else
    {
        if (I == BRIGHTNESS_OPTION)
            GetPlayerOwner().SetNormalizedGamma(float(NewItem) / 10.0);
        else if (I == PROJECTORS_OPTION)
            UpdateShadowsOption();
        Options[QUALITY_OPTION].Current = MatchPreset();
    }
    UpdateAButton();
}

// fills the rows a preset sets (all but brightness) from its ini section
simulated function LoadPreset(int Preset)
{
    local string ConfigKey, Value;

    ConfigKey = PresetKeys[Preset];
    Options[TEXTURE_OPTION].Current = Preset;
    if (GetPlayerOwner().GetConfigValue(ConfigKey, "DropLODBy", Value))
        Options[CHARACTER_OPTION].Current = Clamp(2 - int(Value), 0, 2);
    if (GetPlayerOwner().GetConfigValue(ConfigKey, "BumpmappingQuality", Value))
        Options[BUMP_OPTION].Current = Clamp(int(Value), 0, 2);
    if (GetPlayerOwner().GetConfigValue(ConfigKey, "BlurEnabled", Value))
        Options[BLUR_OPTION].Current = OnOff(bool(Value));
    if (GetPlayerOwner().GetConfigValue(ConfigKey, "BloomQuality", Value))
        Options[BLOOM_OPTION].Current = Clamp(int(Value), 0, 2);
    if (GetPlayerOwner().GetConfigValue(ConfigKey, "Projectors", Value))
        Options[PROJECTORS_OPTION].Current = OnOff(bool(Value));
    if (GetPlayerOwner().GetConfigValue(ConfigKey, "Shadows", Value))
        Options[SHADOWS_OPTION].Current = OnOff(bool(Value));
    UpdateShadowsOption();
}

// the preset the rows match, or custom
simulated function int MatchPreset()
{
    local string ConfigKey, Value;
    local int I;

    for (I = 0; I < NUM_PRESETS; I++)
    {
        ConfigKey = PresetKeys[I];
        if (Options[TEXTURE_OPTION].Current != I)
            continue;
        if (GetPlayerOwner().GetConfigValue(ConfigKey, "DropLODBy", Value) && Options[CHARACTER_OPTION].Current != 2 - int(Value))
            continue;
        if (GetPlayerOwner().GetConfigValue(ConfigKey, "BumpmappingQuality", Value) && Options[BUMP_OPTION].Current != int(Value))
            continue;
        if (GetPlayerOwner().GetConfigValue(ConfigKey, "BlurEnabled", Value) && Options[BLUR_OPTION].Current != OnOff(bool(Value)))
            continue;
        if (GetPlayerOwner().GetConfigValue(ConfigKey, "BloomQuality", Value) && Options[BLOOM_OPTION].Current != int(Value))
            continue;
        if (GetPlayerOwner().GetConfigValue(ConfigKey, "Projectors", Value) && Options[PROJECTORS_OPTION].Current != OnOff(bool(Value)))
            continue;
        if (GetPlayerOwner().GetConfigValue(ConfigKey, "Shadows", Value) && Options[SHADOWS_OPTION].Current != OnOff(bool(Value)))
            continue;
        return I;
    }
    return CUSTOM;
}

// the rows read ON first
simulated function int OnOff(bool bOn)
{
    if (bOn)
        return 0;
    return 1;
}

// squad shadows are projectors: with projectors off they are off and greyed out
simulated function UpdateShadowsOption()
{
    if (Options[PROJECTORS_OPTION].Current == 0)
    {
        RestoreOptionColor(SHADOWS_OPTION);
        Options[SHADOWS_OPTION].bDisabled = 0;
        OptionLeftArrows[SHADOWS_OPTION].bDisabled = 0;
        OptionRightArrows[SHADOWS_OPTION].bDisabled = 0;
    }
    else
    {
        Options[SHADOWS_OPTION].Current = 1;
        SetOptionColor(SHADOWS_OPTION, 128);
        Options[SHADOWS_OPTION].bDisabled = 1;
        OptionLeftArrows[SHADOWS_OPTION].bDisabled = 1;
        OptionRightArrows[SHADOWS_OPTION].bDisabled = 1;
    }
}

// the row's colours as the projectors row above it has them, which nothing recolours
simulated function RestoreOptionColor(int I)
{
    Options[I].Blurred.DrawColor = Options[PROJECTORS_OPTION].Blurred.DrawColor;
    OptionLabels[I].DrawColor = OptionLabels[PROJECTORS_OPTION].DrawColor;
    OptionLeftArrows[I].Blurred.DrawColor = OptionLeftArrows[PROJECTORS_OPTION].Blurred.DrawColor;
    OptionRightArrows[I].Blurred.DrawColor = OptionRightArrows[PROJECTORS_OPTION].Blurred.DrawColor;
}

simulated function SetOptionColor(int I, int Level)
{
    Options[I].Blurred.DrawColor.R = Level;
    Options[I].Blurred.DrawColor.G = Level;
    Options[I].Blurred.DrawColor.B = Level;
    OptionLabels[I].DrawColor.R = Level;
    OptionLabels[I].DrawColor.G = Level;
    OptionLabels[I].DrawColor.B = Level;
    OptionLeftArrows[I].Blurred.DrawColor.R = Level;
    OptionLeftArrows[I].Blurred.DrawColor.G = Level;
    OptionLeftArrows[I].Blurred.DrawColor.B = Level;
    OptionRightArrows[I].Blurred.DrawColor.R = Level;
    OptionRightArrows[I].Blurred.DrawColor.G = Level;
    OptionRightArrows[I].Blurred.DrawColor.B = Level;
}

simulated function Refresh()
{
    local int I, Value;

    Value = int(GetPlayerOwner().GetNormalizedGamma() * 10.0 + 0.5);
    Options[BRIGHTNESS_OPTION].Current = Clamp(Value, 0, 10);
    Options[TEXTURE_OPTION].Current = MatchTextureDetail();
    Options[CHARACTER_OPTION].Current = Clamp(2 - GetPlayerOwner().GetCharacterLODLevel(), 0, 2);
    Options[BUMP_OPTION].Current = Clamp(GetPlayerOwner().GetBumpmappingQuality(), 0, 2);
    Options[BLUR_OPTION].Current = OnOff(GetPlayerOwner().GetBlurEnabled());
    Options[BLOOM_OPTION].Current = Clamp(GetPlayerOwner().GetBloomQuality(), 0, 2);
    Options[PROJECTORS_OPTION].Current = OnOff(GetPlayerOwner().GetProjectorsEnabled());
    Options[SHADOWS_OPTION].Current = OnOff(GetPlayerOwner().GetShadowsEnabled());
    UpdateShadowsOption();
    Options[QUALITY_OPTION].Current = MatchPreset();
    for (I = 0; I < NUM_OPTIONS; I++)
        PreviousSettings[I] = Options[I].Current;
}

// the texture detail presets, as the pc graphics menu has them
simulated function int TextureDetailSettingToValue(string Setting)
{
    local string Cmp;

    Cmp = Caps(Setting);
    if (Cmp == "ULTRAHIGH")
        return 0;
    if (Cmp == "VERYHIGH")
        return 1;
    if (Cmp == "HIGH")
        return 2;
    if (Cmp == "HIGHER")
        return 3;
    if (Cmp == "NORMAL")
        return 4;
    if (Cmp == "LOWER")
        return 5;
    if (Cmp == "LOW")
        return 6;
    if (Cmp == "VERYLOW")
        return 7;
    if (Cmp == "ULTRALOW")
        return 8;
    return 0;
}

simulated function int PresetTextureDetail(string ConfigKey, string Key)
{
    local string Value;

    GetPlayerOwner().GetConfigValue(ConfigKey, Key, Value);
    return TextureDetailSettingToValue(Value);
}

simulated function UseTextureDetailPreset(string ConfigKey)
{
    GetPlayerOwner().SetTextureDetail(PresetTextureDetail(ConfigKey, "TextureDetailInterface"),
        PresetTextureDetail(ConfigKey, "TextureDetailTerrain"), PresetTextureDetail(ConfigKey, "TextureDetailWeaponSkin"),
        PresetTextureDetail(ConfigKey, "TextureDetailPlayerSkin"), PresetTextureDetail(ConfigKey, "TextureDetailWorld"),
        PresetTextureDetail(ConfigKey, "TextureDetailRenderMap"), PresetTextureDetail(ConfigKey, "TextureDetailLightmap"));
}

simulated function int MatchTextureDetail()
{
    local int Interface, Terrain, WeaponSkin, PlayerSkin, World, RenderMap, LightMap;
    local string ConfigKey;
    local int I;

    GetPlayerOwner().GetTextureDetail(Interface, Terrain, WeaponSkin, PlayerSkin, World, RenderMap, LightMap);
    for (I = 0; I < NUM_PRESETS; I++)
    {
        ConfigKey = PresetKeys[I];
        if (PresetTextureDetail(ConfigKey, "TextureDetailInterface") == Interface
            && PresetTextureDetail(ConfigKey, "TextureDetailTerrain") == Terrain
            && PresetTextureDetail(ConfigKey, "TextureDetailWeaponSkin") == WeaponSkin
            && PresetTextureDetail(ConfigKey, "TextureDetailPlayerSkin") == PlayerSkin
            && PresetTextureDetail(ConfigKey, "TextureDetailWorld") == World
            && PresetTextureDetail(ConfigKey, "TextureDetailRenderMap") == RenderMap
            && PresetTextureDetail(ConfigKey, "TextureDetailLightmap") == LightMap)
            return I;
    }
    return CUSTOM;
}

defaultproperties
{
    Label=(MenuFont=Font'OrbitFonts.OrbitBold15',Text="GRAPHICS OPTIONS",DrawPivot=DP_MiddleMiddle,PosX=0.5,PosY=0.108333,ScaleX=1.75,ScaleY=1.75,Style="LabelText")
    OptionLabels[0]=(MenuFont=Font'OrbitFonts.OrbitBold15',Text="GRAPHICS QUALITY",DrawPivot=DP_MiddleMiddle,PosX=0.2875,PosY=0.258333,ScaleX=1,ScaleY=1,Pass=2,Style="LabelText")
    OptionLabels[1]=(Text="BRIGHTNESS",PosY=0.316666)
    OptionLabels[2]=(Text="TEXTURE QUALITY",PosY=0.375)
    OptionLabels[3]=(Text="CHARACTER DETAIL",PosY=0.433333)
    OptionLabels[4]=(Text="BUMPMAPPING QUALITY",PosY=0.491666)
    OptionLabels[5]=(Text="BLUR EFFECTS",PosY=0.55)
    OptionLabels[6]=(Text="BLOOM EFFECTS",PosY=0.608333)
    OptionLabels[7]=(Text="PROJECTORS",PosY=0.666666)
    OptionLabels[8]=(Text="SQUAD SHADOWS",PosY=0.725)
    Options[0]=(Items=("LOWEST","LOW","MEDIUM","HIGH","HIGHEST","CUSTOM"),Blurred=(PosX=0.7125,PosY=0.258333),BackgroundBlurred=(PosX=0.7125,PosY=0.258333,ScaleX=0.32,ScaleY=0.04333),OnLeft="OnLeft",OnRight="OnRight",Pass=2,Style="ButtonEnumStyle1")
    Options[1]=(Items=("0","1","2","3","4","5","6","7","8","9","10"),Blurred=(PosY=0.316666),BackgroundBlurred=(PosY=0.316666))
    Options[2]=(Items=("LOWEST","LOW","MEDIUM","HIGH","HIGHEST","CUSTOM"),Blurred=(PosY=0.375),BackgroundBlurred=(PosY=0.375))
    Options[3]=(Items=("LOW","MEDIUM","HIGH"),Blurred=(PosY=0.433333),BackgroundBlurred=(PosY=0.433333))
    Options[4]=(Items=("LOW","MEDIUM","HIGH"),Blurred=(PosY=0.491666),BackgroundBlurred=(PosY=0.491666))
    Options[5]=(Items=("ON","OFF"),Blurred=(PosY=0.55),BackgroundBlurred=(PosY=0.55))
    Options[6]=(Items=("NONE","LOW","HIGH"),Blurred=(PosY=0.608333),BackgroundBlurred=(PosY=0.608333))
    Options[7]=(Items=("ON","OFF"),Blurred=(PosY=0.666666),BackgroundBlurred=(PosY=0.666666))
    Options[8]=(Items=("ON","OFF"),Blurred=(PosY=0.725),BackgroundBlurred=(PosY=0.725))
    OptionLeftArrows[0]=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowLeft',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.52875,PosY=0.258333,ScaleX=0.75,ScaleY=0.75),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.9,ScaleY=0.9),bIgnoreController=1,OnSelect="OnLeft",Pass=2)
    OptionLeftArrows[1]=(Blurred=(PosX=0.52875,PosY=0.316666))
    OptionLeftArrows[2]=(Blurred=(PosX=0.52875,PosY=0.375))
    OptionLeftArrows[3]=(Blurred=(PosX=0.52875,PosY=0.433333))
    OptionLeftArrows[4]=(Blurred=(PosX=0.52875,PosY=0.491666))
    OptionLeftArrows[5]=(Blurred=(PosX=0.52875,PosY=0.55))
    OptionLeftArrows[6]=(Blurred=(PosX=0.52875,PosY=0.608333))
    OptionLeftArrows[7]=(Blurred=(PosX=0.52875,PosY=0.666666))
    OptionLeftArrows[8]=(Blurred=(PosX=0.52875,PosY=0.725))
    OptionRightArrows[0]=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowRight',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.8975,PosY=0.258333,ScaleX=0.75,ScaleY=0.75),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.9,ScaleY=0.9),bIgnoreController=1,OnSelect="OnRight",Pass=2)
    OptionRightArrows[1]=(Blurred=(PosX=0.8975,PosY=0.316666))
    OptionRightArrows[2]=(Blurred=(PosX=0.8975,PosY=0.375))
    OptionRightArrows[3]=(Blurred=(PosX=0.8975,PosY=0.433333))
    OptionRightArrows[4]=(Blurred=(PosX=0.8975,PosY=0.491666))
    OptionRightArrows[5]=(Blurred=(PosX=0.8975,PosY=0.55))
    OptionRightArrows[6]=(Blurred=(PosX=0.8975,PosY=0.608333))
    OptionRightArrows[7]=(Blurred=(PosX=0.8975,PosY=0.666666))
    OptionRightArrows[8]=(Blurred=(PosX=0.8975,PosY=0.725))
    PresetKeys[0]="GraphicsQualityLowest"
    PresetKeys[1]="GraphicsQualityLow"
    PresetKeys[2]="GraphicsQualityMedium"
    PresetKeys[3]="GraphicsQualityHigh"
    PresetKeys[4]="GraphicsQualityHighest"
    ApplySettingsConfirm="APPLY SETTINGS?"
    XLabel=(Text=": RESTORE DEFAULTS")
    XButton=(Blurred=(Text="RESTORE DEFAULTS"))
    ALabel=(Text="ACCEPT :")
    AButton=(Blurred=(Text="ACCEPT"))
    Background=(bHidden=1)
}
