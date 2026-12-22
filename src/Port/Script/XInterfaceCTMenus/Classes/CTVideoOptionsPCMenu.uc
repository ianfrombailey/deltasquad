// the port's video options as a tab of the pc options menu, beside game, sound, graphics and controls. it takes the
// graphics tab's page (its frame, tabs, rows, apply and accept-or-revert) and uses the first eleven rows for the
// settings the main menu's video options change (display mode, aspect ratio, resolution, frame rate limit, vsync, hdr,
// anti-aliasing, upscaling, supersampling, anisotropic filtering and the render device, which the next start uses), through the same PORTVIDEO console commands.
class CTVideoOptionsPCMenu extends CTGraphicsOptionsPCMenu
    transient;

const NUM_VIDEO = 11;
const ASPECT_ROW = 2;
const RESOLUTION_ROW = 3;
const FRAME_ROW = 4;
const UPSCALER_ROW = 8;
const AA_ROW = 7;
const SSAA_ROW = 9;

var() MenuButtonText GraphicsTab;
// the PORTVIDEO name of each row
var() string VideoKeys[11];
// the same place in another aspect's list is another resolution, so the resolution is kept as text
var() string PreviousResolution;

simulated function GraphicsSelected()
{
    if (Apply.bHidden == 0)
        ApplySelected();
    else
        GotoMenuClass("XInterfaceCTMenus.CTGraphicsOptionsPCMenu");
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

// called from the graphics page's Init
simulated function Refresh(bool bResetPrevious, bool bGraphicsSettingRefresh)
{
    local int I;

    BuildFrameLimits();
    BuildUpscalers();
    for (I = 0; I < NUM_VIDEO; I++)
    {
        if (I == RESOLUTION_ROW)
            RebuildResolutions(Options[RESOLUTION_ROW].Items[Options[RESOLUTION_ROW].Current]);
        SelectValue(I, ConsoleCommand("PORTVIDEO GET" @ VideoKeys[I]));
        if (bResetPrevious)
            PreviousSettings[I] = Options[I].Current;
    }
    if (bResetPrevious)
        PreviousResolution = CurrentResolution();
    UpdateUpscalerRows();
    UpdateApply();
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


simulated function ChangeOption(int I, int Delta)
{
    local int NewItem;

    if (I < 0 || I >= NUM_VIDEO)
        return;
    NewItem = Options[I].Current + Delta;
    if (NewItem >= Options[I].Items.Length)
        NewItem = 0;
    else if (NewItem < 0)
        NewItem = Options[I].Items.Length - 1;
    Options[I].Current = NewItem;
    if (I == ASPECT_ROW)
        RebuildResolutions(CurrentResolution());
    if (I == UPSCALER_ROW)
        UpdateUpscalerRows();
    UpdateApply();
}

simulated function ApplySettings(bool bFromRestore)
{
    local int I;

    for (I = 0; I < NUM_VIDEO; I++)
        ConsoleCommand("PORTVIDEO SET" @ VideoKeys[I] @ Options[I].Items[Options[I].Current]);
}

simulated function RestorePrevious()
{
    local int I;

    for (I = 0; I < NUM_VIDEO; I++)
    {
        if (I == RESOLUTION_ROW)
            continue;
        Options[I].Current = PreviousSettings[I];
        DirtyBeforeApply[I] = 0;
    }
    RebuildResolutions(PreviousResolution);
    UpdateUpscalerRows();
}

// the accept-or-revert countdown closing: the graphics page keeps or puts back the rows, and the resolution goes with them
simulated function bool MenuClosed(Menu closingMenu)
{
    if (!Super.MenuClosed(closingMenu))
        return false;
    PreviousResolution = CurrentResolution();
    UpdateApply();
    return true;
}

// the defaults follow the host's screen, so the client gives them
simulated function SetRecommendedSelected()
{
    local int I;

    for (I = 0; I < NUM_VIDEO; I++)
    {
        SelectValue(I, ConsoleCommand("PORTVIDEO DEFAULT" @ VideoKeys[I]));
        if (I == ASPECT_ROW)
            RebuildResolutions(CurrentResolution());
    }
    UpdateUpscalerRows();
    UpdateApply();
}

simulated function bool VideoChanged()
{
    local int I;

    for (I = 0; I < NUM_VIDEO; I++)
    {
        if (I != RESOLUTION_ROW && PreviousSettings[I] != Options[I].Current)
            return true;
    }
    return PreviousResolution != CurrentResolution();
}

simulated function UpdateApply()
{
    if (VideoChanged())
        Apply.bHidden = 0;
    else
        Apply.bHidden = 1;
}

simulated function string CurrentResolution()
{
    if (Options[RESOLUTION_ROW].Current < 0 || Options[RESOLUTION_ROW].Current >= Options[RESOLUTION_ROW].Items.Length)
        return "";
    return Options[RESOLUTION_ROW].Items[Options[RESOLUTION_ROW].Current];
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

// the resolution list follows the aspect ratio; the client sends it as one comma separated line. Selected stays
// chosen if the new list has it, otherwise the first item is.
simulated function RebuildResolutions(string Selected)
{
    local string List, Item;
    local int Pos;

    List = ConsoleCommand("PORTVIDEO RESOLUTIONS" @ Options[ASPECT_ROW].Items[Options[ASPECT_ROW].Current]);
    Options[RESOLUTION_ROW].Items.Length = 0;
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
        Options[RESOLUTION_ROW].Items[Options[RESOLUTION_ROW].Items.Length] = Item;
    }
    Options[RESOLUTION_ROW].Current = 0;
    SelectValue(RESOLUTION_ROW, Selected);
}

defaultproperties
{
    VideoKeys[0]="RenderDevice"
    VideoKeys[1]="DisplayMode"
    VideoKeys[2]="AspectRatio"
    VideoKeys[3]="Resolution"
    VideoKeys[4]="FrameLimit"
    VideoKeys[5]="VSync"
    VideoKeys[6]="HDR"
    VideoKeys[7]="AA"
    VideoKeys[8]="Upscaler"
    VideoKeys[9]="SSAA"
    VideoKeys[10]="Anisotropy"
    GraphicsLabel=(Text="VIDEO",PosY=0.4)
    GraphicsLabelBackground=(PosY=0.4)
    GraphicsLabelConnector=(PosY=0.4)
    GraphicsTab=(Blurred=(Text="GRAPHICS",DrawPivot=DP_MiddleLeft,PosX=0.05375,PosY=0.3),BackgroundBlurred=(DrawPivot=DP_MiddleLeft,PosX=0.04375,PosY=0.3,ScaleX=0.245,ScaleY=0.04333),OnSelect="GraphicsSelected",Style="ButtonTextStyle1")
    VideoTab=(bHidden=1,bDisabled=1,Blurred=(bHidden=1),BackgroundBlurred=(bHidden=1))
    Sound=(OnSelect="PortSoundSelected")
    OptionLabels[0]=(Text="RENDER DEVICE")
    OptionLabels[1]=(Text="DISPLAY MODE")
    OptionLabels[2]=(Text="ASPECT RATIO",PosY=0.2)
    OptionLabels[3]=(Text="RESOLUTION",PosY=0.24)
    OptionLabels[4]=(Text="FRAME RATE LIMIT",PosY=0.28)
    OptionLabels[5]=(Text="VSYNC",PosY=0.32)
    OptionLabels[6]=(Text="HDR",PosY=0.36)
    OptionLabels[7]=(Text="ANTI-ALIASING",PosY=0.4)
    OptionLabels[8]=(Text="UPSCALING",PosY=0.44)
    OptionLabels[9]=(Text="SUPERSAMPLING (SSAA)",PosY=0.48)
    OptionLabels[10]=(Text="ANISOTROPIC FILTERING",PosY=0.52,bHidden=0)
    Options[0]=(Items=("VULKAN","DIRECTX 11"),Current=0)
    Options[1]=(Items=("WINDOWED","FULLSCREEN"),Current=0)
    Options[2]=(Items=("4:3","16:10","16:9","21:9","32:9"),Current=0,Blurred=(PosY=0.2),BackgroundBlurred=(PosY=0.2))
    Options[3]=(Items=("640 X 480"),Current=0,Blurred=(PosY=0.24),BackgroundBlurred=(PosY=0.24))
    Options[4]=(Items=("30","60","120","UNLIMITED"),Current=0,Blurred=(PosY=0.28),BackgroundBlurred=(PosY=0.28))
    Options[5]=(Items=("OFF","ON"),Current=0,Blurred=(PosY=0.32),BackgroundBlurred=(PosY=0.32))
    Options[6]=(Items=("OFF","ON"),Current=0,Blurred=(PosY=0.36),BackgroundBlurred=(PosY=0.36))
    Options[7]=(Items=("OFF","FXAA","SMAA","TAA"),Current=0,Blurred=(PosY=0.4),BackgroundBlurred=(PosY=0.4))
    Options[8]=(Items=("OFF","FSR 1.0"),Current=0,Blurred=(PosY=0.44),BackgroundBlurred=(PosY=0.44))
    Options[9]=(Items=("OFF","1.5X","2X","3X"),Current=0,Blurred=(PosY=0.48),BackgroundBlurred=(PosY=0.48))
    Options[10]=(Items=("OFF","2X","4X","8X","16X"),Current=0,bHidden=0,bDisabled=0,Blurred=(PosY=0.52,bHidden=0),BackgroundBlurred=(PosY=0.52,bHidden=0))
    OptionLeftArrows[10]=(bHidden=0,bDisabled=0,Blurred=(PosY=0.52,bHidden=0))
    OptionRightArrows[10]=(bHidden=0,bDisabled=0,Blurred=(PosY=0.52,bHidden=0))
    // row 10 is the anisotropic filtering row. row 11 of the graphics page is the game's own fsaa, which the video rows replace; a page's defaults do not
    // carry over what the extended graphics page hides, so it is hidden here
    OptionLabels[11]=(bHidden=1)
    Options[11]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1),BackgroundBlurred=(bHidden=1))
    OptionLeftArrows[11]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionRightArrows[11]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionLeftArrows[2]=(Blurred=(PosY=0.2))
    OptionLeftArrows[3]=(Blurred=(PosY=0.24))
    OptionLeftArrows[4]=(Blurred=(PosY=0.28))
    OptionLeftArrows[5]=(Blurred=(PosY=0.32))
    OptionLeftArrows[6]=(Blurred=(PosY=0.36))
    OptionLeftArrows[7]=(Blurred=(PosY=0.4))
    OptionLeftArrows[8]=(Blurred=(PosY=0.44))
    OptionLeftArrows[9]=(Blurred=(PosY=0.48))
    OptionRightArrows[2]=(Blurred=(PosY=0.2))
    OptionRightArrows[3]=(Blurred=(PosY=0.24))
    OptionRightArrows[4]=(Blurred=(PosY=0.28))
    OptionRightArrows[5]=(Blurred=(PosY=0.32))
    OptionRightArrows[6]=(Blurred=(PosY=0.36))
    OptionRightArrows[7]=(Blurred=(PosY=0.4))
    OptionRightArrows[8]=(Blurred=(PosY=0.44))
    OptionRightArrows[9]=(Blurred=(PosY=0.48))
    OptionApplyRestartRequired[10]=0
}
