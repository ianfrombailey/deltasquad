// adds the port's video options and the pc graphics options to the game's options menu: game, hud, sound, graphics,
// video, controller. with the pc graphics options brightness moves from sound / graphics to graphics, so that button
// becomes sound options.
extend class CTOptionsXboxMenu;

var() MenuButtonText VideoOptions;
var() MenuButtonText GraphicsOptions;

simulated function VideoOptionsSelected()
{
    CallMenuClass("XInterfaceCTMenus.CTVideoOptionsMenu");
}

simulated function GraphicsOptionsSelected()
{
    CallMenuClass("XInterfaceCTMenus.CTGraphicsOptionsMenu");
}

// the sound options with the port's speakers row, where the pc graphics options have the brightness; else the game's page
simulated function SoundOptionsSelected()
{
    if (HasGraphicsOptions())
        CallMenuClass("XInterfaceCTMenus.CTPortSoundOptionsMenu");
    else
        CallMenuClass("XInterfaceCTMenus.CTSoundGraphicsOptionsXBoxMenu");
}

// the controller button opens the controls page of the pc game, which binds keyboard, mouse and controller together
simulated function ControlsSelected()
{
    ConsoleCommand("PORTUI CONTROLSONLY 1");
    CallMenuClass("XInterfaceCTMenus.CTControlsOptionsPCMenu");
}

// the pc graphics options need the pc game's quality presets, which only its ini has
simulated function bool HasGraphicsOptions()
{
    local string ConfigKey;

    return GetPlayerOwner() != none && GetPlayerOwner().GetConfigValue("VideoSettings", "DefaultConfig", ConfigKey);
}

// called from Init, after the menu has filled each button's focused look from its blurred one, so both change. a port without video options (the vita) hides that button, a game without the pc presets the
// graphics one, and the buttons left are spaced out again: four at the xbox's own spots.
simulated function UpdateGamePadIndex()
{
    local int Count, Slot;
    local float Top, Step;
    local bool bVideo, bGraphics;

    super.UpdateGamePadIndex();
    bVideo = ConsoleCommand("PORTVIDEO AVAILABLE") != "0";
    bGraphics = HasGraphicsOptions();
    if (!bVideo)
    {
        VideoOptions.bHidden = 1;
        VideoOptions.bDisabled = 1;
        VideoOptions.Blurred.bHidden = 1;
        VideoOptions.BackgroundBlurred.bHidden = 1;
    }
    Options[3].Blurred.Text = "CONTROLS";
    Options[3].Focused.Text = "CONTROLS";
    if (bGraphics)
    {
        Options[2].Blurred.Text = "SOUND OPTIONS";
        Options[2].Focused.Text = "SOUND OPTIONS";
    }
    else
    {
        GraphicsOptions.bHidden = 1;
        GraphicsOptions.bDisabled = 1;
        GraphicsOptions.Blurred.bHidden = 1;
        GraphicsOptions.BackgroundBlurred.bHidden = 1;
    }

    Count = 4;
    if (bVideo)
        Count++;
    if (bGraphics)
        Count++;
    Top = 0.35;
    Step = 0.1;
    if (Count == 5)
        Step = 0.08;
    else if (Count == 6)
    {
        Top = 0.33;
        Step = 0.07;
    }
    for (Slot = 0; Slot < 3; Slot++)
    {
        Options[Slot].Blurred.PosY = Top + Step * Slot;
        Options[Slot].BackgroundBlurred.PosY = Top + Step * Slot;
        Options[Slot].Focused.PosY = Top + Step * Slot;
        Options[Slot].BackgroundFocused.PosY = Top + Step * Slot;
    }
    if (bGraphics)
    {
        GraphicsOptions.Blurred.PosY = Top + Step * Slot;
        GraphicsOptions.BackgroundBlurred.PosY = Top + Step * Slot;
        GraphicsOptions.Focused.PosY = Top + Step * Slot;
        GraphicsOptions.BackgroundFocused.PosY = Top + Step * Slot;
        Slot++;
    }
    if (bVideo)
    {
        VideoOptions.Blurred.PosY = Top + Step * Slot;
        VideoOptions.BackgroundBlurred.PosY = Top + Step * Slot;
        VideoOptions.Focused.PosY = Top + Step * Slot;
        VideoOptions.BackgroundFocused.PosY = Top + Step * Slot;
        Slot++;
    }
    Options[3].Blurred.PosY = Top + Step * Slot;
    Options[3].BackgroundBlurred.PosY = Top + Step * Slot;
    Options[3].Focused.PosY = Top + Step * Slot;
    Options[3].BackgroundFocused.PosY = Top + Step * Slot;
}

defaultproperties
{
    Options[1]=(Blurred=(PosY=0.43),BackgroundBlurred=(PosY=0.43))
    Options[2]=(OnSelect="SoundOptionsSelected",Blurred=(PosY=0.51),BackgroundBlurred=(PosY=0.51))
    Options[3]=(OnSelect="ControlsSelected",Blurred=(PosY=0.67),BackgroundBlurred=(PosY=0.67))
    VideoOptions=(Blurred=(Text="VIDEO OPTIONS",PosX=0.5,PosY=0.59),BackgroundBlurred=(PosX=0.5,PosY=0.59,ScaleX=0.6125,ScaleY=0.04333),OnSelect="VideoOptionsSelected",Style="ButtonTextStyle1")
    GraphicsOptions=(Blurred=(Text="GRAPHICS OPTIONS",PosX=0.5,PosY=0.54),BackgroundBlurred=(PosX=0.5,PosY=0.54,ScaleX=0.6125,ScaleY=0.04333),OnSelect="GraphicsOptionsSelected",Style="ButtonTextStyle1")
}
