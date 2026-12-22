// with the pc graphics options in the options menu, brightness lives there, and this menu is sound only
extend class CTSoundGraphicsOptionsXboxMenu;

// called from Init, before Refresh
simulated function UpdateGamePadIndex()
{
    local string ConfigKey;

    super.UpdateGamePadIndex();
    if (GetPlayerOwner() == none || !GetPlayerOwner().GetConfigValue("VideoSettings", "DefaultConfig", ConfigKey))
        return;
    GraphicsLabel.bHidden = 1;
    OptionLabels[3].bHidden = 1;
    Options[3].bHidden = 1;
    Options[3].bDisabled = 1;
    Options[3].Blurred.bHidden = 1;
    Options[3].BackgroundBlurred.bHidden = 1;
    OptionLeftArrows[3].bHidden = 1;
    OptionLeftArrows[3].bDisabled = 1;
    OptionLeftArrows[3].Blurred.bHidden = 1;
    OptionRightArrows[3].bHidden = 1;
    OptionRightArrows[3].bDisabled = 1;
    OptionRightArrows[3].Blurred.bHidden = 1;
    // the hidden row still takes part in restore defaults and accept: its default is the brightness there is, so
    // neither changes it
    OptionDefaults[3] = int(GetPlayerOwner().GetNormalizedGamma() * 10.0 + 0.5);
}
