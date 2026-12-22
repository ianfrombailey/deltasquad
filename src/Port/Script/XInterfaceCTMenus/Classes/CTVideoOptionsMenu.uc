// the port's video options, laid out and behaving like the game's sound and graphics options. changes apply on
// accept. the port's client keeps the values and answers the PORTVIDEO console commands.
class CTVideoOptionsMenu extends MenuTemplateTitledBXA
    transient;

const NUM_OPTIONS = 11;
const RESOLUTION_OPTION = 3;
const ASPECT_OPTION = 2;
const FRAME_ROW = 4;
const UPSCALER_ROW = 8;
const AA_ROW = 7;
const SSAA_ROW = 9;

var() MenuText Label;
var() MenuText OptionLabels[11];
var() MenuButtonEnum Options[11];
var() MenuButtonSprite OptionLeftArrows[11];
var() MenuButtonSprite OptionRightArrows[11];
// the PORTVIDEO name of each option; restore defaults asks the client, since the defaults follow the host's screen
var() string OptionKeys[11];
var() int PreviousSettings[11];
var() string PreviousResolution;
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

simulated function OnXButton()
{
    local int I;

    for (I = 0; I < NUM_OPTIONS; I++)
    {
        SelectValue(I, ConsoleCommand("PORTVIDEO DEFAULT" @ OptionKeys[I]));
        if (I == ASPECT_OPTION)
            UpdateResolutions();
    }
    UpdateUpscalerRows();
    UpdateAButton();
}

simulated function Apply()
{
    local int I;

    for (I = 0; I < NUM_OPTIONS; I++)
    {
        ConsoleCommand("PORTVIDEO SET" @ OptionKeys[I] @ Options[I].Items[Options[I].Current]);
        PreviousSettings[I] = Options[I].Current;
    }
    PreviousResolution = Options[RESOLUTION_OPTION].Items[Options[RESOLUTION_OPTION].Current];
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
    // the same place in another aspect's list is another resolution
    return PreviousResolution != Options[RESOLUTION_OPTION].Items[Options[RESOLUTION_OPTION].Current];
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

    NewItem = Options[I].Current + Delta;
    if (NewItem >= Options[I].Items.Length)
    {
        if (Options[I].bNoWrap == 0)
            NewItem = 0;
        else
            NewItem = Options[I].Items.Length - 1;
    }
    else if (NewItem < 0)
    {
        if (Options[I].bNoWrap == 0)
            NewItem = Options[I].Items.Length - 1;
        else
            NewItem = 0;
    }
    Options[I].Current = NewItem;
    if (I == ASPECT_OPTION)
        UpdateResolutions();
    if (I == UPSCALER_ROW)
        UpdateUpscalerRows();
    UpdateAButton();
}

// picks the item that reads Value, leaving the choice alone when none does
simulated function SelectValue(int I, string Value)
{
    local int J;

    for (J = 0; J < Options[I].Items.Length; J++)
    {
        if (Options[I].Items[J] ~= Value)
        {
            Options[I].Current = J;
            return;
        }
    }
}

// the resolution list follows the aspect ratio. the client sends it as one comma separated line.
simulated function UpdateResolutions()
{
    local string List, Item, Selected;
    local int Pos;

    Selected = Options[RESOLUTION_OPTION].Items[Options[RESOLUTION_OPTION].Current];
    List = ConsoleCommand("PORTVIDEO RESOLUTIONS" @ Options[ASPECT_OPTION].Items[Options[ASPECT_OPTION].Current]);
    Options[RESOLUTION_OPTION].Items.Length = 0;
    while (List != "")
    {
        Pos = InStr(List, ",");
        if (Pos < 0)
        {
            Item = List;
            List = "";
        }
        else
        {
            Item = Left(List, Pos);
            List = Mid(List, Pos + 1);
        }
        Options[RESOLUTION_OPTION].Items[Options[RESOLUTION_OPTION].Items.Length] = Item;
    }
    Options[RESOLUTION_OPTION].Current = 0;
    SelectValue(RESOLUTION_OPTION, Selected);
}

// the upscalers this card runs, from the client as one comma separated line. FSR 3.1 and FSR 4 are only listed where their DLLs are and
// the card can run them, so a card without FSR 4 never shows it.
simulated function BuildUpscalers()
{
    local string List, Item;
    local int Pos;

    List = ConsoleCommand("PORTVIDEO UPSCALERS");
    if (List == "")
        return;
    Options[UPSCALER_ROW].Items.Length = 0;
    while (List != "")
    {
        Pos = InStr(List, ",");
        if (Pos < 0)
        {
            Item = List;
            List = "";
        }
        else
        {
            Item = Left(List, Pos);
            List = Mid(List, Pos + 1);
        }
        Options[UPSCALER_ROW].Items[Options[UPSCALER_ROW].Items.Length] = Item;
    }
    Options[UPSCALER_ROW].Current = 0;
}

// the frame rate limit is every whole number from 30 to 360, then UNLIMITED (left of 30 wraps to it)
simulated function BuildFrameLimits()
{
    local int F;

    Options[FRAME_ROW].Items.Length = 0;
    for (F = 30; F <= 360; F++)
        Options[FRAME_ROW].Items[Options[FRAME_ROW].Items.Length] = string(F);
    Options[FRAME_ROW].Items[Options[FRAME_ROW].Items.Length] = "UNLIMITED";
}

simulated function Refresh()
{
    local int I;

    BuildFrameLimits();
    BuildUpscalers();
    for (I = 0; I < NUM_OPTIONS; I++)
    {
        if (I == RESOLUTION_OPTION)
            UpdateResolutions();
        SelectValue(I, ConsoleCommand("PORTVIDEO GET" @ OptionKeys[I]));
        PreviousSettings[I] = Options[I].Current;
    }
    PreviousResolution = Options[RESOLUTION_OPTION].Items[Options[RESOLUTION_OPTION].Current];
    UpdateUpscalerRows();
}

// FSR 3.1 and FSR 4 do their own anti-aliasing and set the render size themselves, so the anti-aliasing and supersampling rows do nothing
// while one is chosen. those rows are greyed and cannot be focused or changed then, and come back with any other upscaler.
simulated function UpdateUpscalerRows()
{
    local string Picked;
    local bool bGrey;

    bGrey = false;
    if (Options[UPSCALER_ROW].Current >= 0 && Options[UPSCALER_ROW].Current < Options[UPSCALER_ROW].Items.Length)
    {
        Picked = Left(Options[UPSCALER_ROW].Items[Options[UPSCALER_ROW].Current], 5);
        if (Picked == "FSR 3" || Picked == "FSR 4")
            bGrey = true;
    }
    GreyRow(AA_ROW, bGrey);
    GreyRow(SSAA_ROW, bGrey);
}

simulated function GreyRow(int I, bool bGrey)
{
    if (bGrey)
    {
        OptionLabels[I].DrawColor.A = 110;
        Options[I].bDisabled = 1;
        Options[I].Blurred.DrawColor.A = 110;
        OptionLeftArrows[I].bDisabled = 1;
        OptionLeftArrows[I].Blurred.DrawColor.A = 110;
        OptionRightArrows[I].bDisabled = 1;
        OptionRightArrows[I].Blurred.DrawColor.A = 110;
    }
    else
    {
        OptionLabels[I].DrawColor.A = 255;
        Options[I].bDisabled = 0;
        Options[I].Blurred.DrawColor.A = 255;
        OptionLeftArrows[I].bDisabled = 0;
        OptionLeftArrows[I].Blurred.DrawColor.A = 255;
        OptionRightArrows[I].bDisabled = 0;
        OptionRightArrows[I].Blurred.DrawColor.A = 255;
    }
}

defaultproperties
{
    Label=(MenuFont=Font'OrbitFonts.OrbitBold15',Text="VIDEO OPTIONS",DrawPivot=DP_MiddleMiddle,PosX=0.5,PosY=0.108333,ScaleX=1.75,ScaleY=1.75,Style="LabelText")
    OptionLabels[0]=(MenuFont=Font'OrbitFonts.OrbitBold15',Text="RENDER DEVICE",DrawPivot=DP_MiddleMiddle,PosX=0.2875,PosY=0.258333,ScaleX=1,ScaleY=1,Pass=2,Style="LabelText")
    OptionLabels[1]=(Text="DISPLAY MODE",PosY=0.316666)
    OptionLabels[2]=(Text="ASPECT RATIO",PosY=0.375)
    OptionLabels[3]=(Text="RESOLUTION",PosY=0.433333)
    OptionLabels[4]=(Text="FRAME RATE LIMIT",PosY=0.491666)
    OptionLabels[5]=(Text="VSYNC",PosY=0.55)
    OptionLabels[6]=(Text="HDR",PosY=0.608333)
    OptionLabels[7]=(Text="ANTI-ALIASING",PosY=0.666666)
    OptionLabels[8]=(Text="UPSCALING",PosY=0.725)
    OptionLabels[9]=(Text="SUPERSAMPLING (SSAA)",PosY=0.783333)
    OptionLabels[10]=(Text="ANISOTROPIC FILTERING",PosY=0.841666)
    Options[0]=(Items=("VULKAN","DIRECTX 11"),Blurred=(PosX=0.7125,PosY=0.258333),BackgroundBlurred=(PosX=0.7125,PosY=0.258333,ScaleX=0.32,ScaleY=0.04333),OnLeft="OnLeft",OnRight="OnRight",Pass=2,Style="ButtonEnumStyle1")
    Options[1]=(Items=("WINDOWED","FULLSCREEN"),Blurred=(PosY=0.316666),BackgroundBlurred=(PosY=0.316666))
    Options[2]=(Items=("4:3","16:10","16:9","21:9","32:9"),Blurred=(PosY=0.375),BackgroundBlurred=(PosY=0.375))
    Options[3]=(Items=("640 X 480"),Blurred=(PosY=0.433333),BackgroundBlurred=(PosY=0.433333))
    Options[4]=(Items=("30","60","120","UNLIMITED"),Blurred=(PosY=0.491666),BackgroundBlurred=(PosY=0.491666))
    Options[5]=(Items=("OFF","ON"),Blurred=(PosY=0.55),BackgroundBlurred=(PosY=0.55))
    Options[6]=(Items=("OFF","ON"),Blurred=(PosY=0.608333),BackgroundBlurred=(PosY=0.608333))
    Options[7]=(Items=("OFF","FXAA","SMAA","TAA"),Blurred=(PosY=0.666666),BackgroundBlurred=(PosY=0.666666))
    Options[8]=(Items=("OFF","FSR 1.0"),Blurred=(PosY=0.725),BackgroundBlurred=(PosY=0.725))
    Options[9]=(Items=("OFF","1.5X","2X","3X"),Blurred=(PosY=0.783333),BackgroundBlurred=(PosY=0.783333))
    Options[10]=(Items=("OFF","2X","4X","8X","16X"),Blurred=(PosY=0.841666),BackgroundBlurred=(PosY=0.841666))
    OptionLeftArrows[0]=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowLeft',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.52875,PosY=0.258333,ScaleX=0.75,ScaleY=0.75),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.9,ScaleY=0.9),bIgnoreController=1,OnSelect="OnLeft",Pass=2)
    OptionLeftArrows[1]=(Blurred=(PosX=0.52875,PosY=0.316666))
    OptionLeftArrows[2]=(Blurred=(PosX=0.52875,PosY=0.375))
    OptionLeftArrows[3]=(Blurred=(PosX=0.52875,PosY=0.433333))
    OptionLeftArrows[4]=(Blurred=(PosX=0.52875,PosY=0.491666))
    OptionLeftArrows[5]=(Blurred=(PosX=0.52875,PosY=0.55))
    OptionLeftArrows[6]=(Blurred=(PosX=0.52875,PosY=0.608333))
    OptionLeftArrows[7]=(Blurred=(PosX=0.52875,PosY=0.666666))
    OptionLeftArrows[8]=(Blurred=(PosX=0.52875,PosY=0.725))
    OptionLeftArrows[9]=(Blurred=(PosX=0.52875,PosY=0.783333))
    OptionLeftArrows[10]=(Blurred=(PosX=0.52875,PosY=0.841666))
    OptionRightArrows[0]=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowRight',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.8975,PosY=0.258333,ScaleX=0.75,ScaleY=0.75),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.9,ScaleY=0.9),bIgnoreController=1,OnSelect="OnRight",Pass=2)
    OptionRightArrows[1]=(Blurred=(PosX=0.8975,PosY=0.316666))
    OptionRightArrows[2]=(Blurred=(PosX=0.8975,PosY=0.375))
    OptionRightArrows[3]=(Blurred=(PosX=0.8975,PosY=0.433333))
    OptionRightArrows[4]=(Blurred=(PosX=0.8975,PosY=0.491666))
    OptionRightArrows[5]=(Blurred=(PosX=0.8975,PosY=0.55))
    OptionRightArrows[6]=(Blurred=(PosX=0.8975,PosY=0.608333))
    OptionRightArrows[7]=(Blurred=(PosX=0.8975,PosY=0.666666))
    OptionRightArrows[8]=(Blurred=(PosX=0.8975,PosY=0.725))
    OptionRightArrows[9]=(Blurred=(PosX=0.8975,PosY=0.783333))
    OptionRightArrows[10]=(Blurred=(PosX=0.8975,PosY=0.841666))
    OptionKeys[0]="RenderDevice"
    OptionKeys[1]="DisplayMode"
    OptionKeys[2]="AspectRatio"
    OptionKeys[3]="Resolution"
    OptionKeys[4]="FrameLimit"
    OptionKeys[5]="VSync"
    OptionKeys[6]="HDR"
    OptionKeys[7]="AA"
    OptionKeys[8]="Upscaler"
    OptionKeys[9]="SSAA"
    OptionKeys[10]="Anisotropy"
    ApplySettingsConfirm="APPLY SETTINGS?"
    XLabel=(Text=": RESTORE DEFAULTS")
    XButton=(Blurred=(Text="RESTORE DEFAULTS"))
    ALabel=(Text="ACCEPT :")
    AButton=(Blurred=(Text="ACCEPT"))
    Background=(bHidden=1)
}
