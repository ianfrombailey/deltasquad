// the main menu's sound options with the port's speakers row: stereo, 5.1 or 7.1. the game's own page has a fourth row
// for brightness, which the pc graphics options took over, so that row is the speakers here. the port's audio reads the
// choice as its channel count and sound quality, and it applies when the game next starts.
class CTPortSoundOptionsMenu extends CTSoundGraphicsOptionsXboxMenu
    transient;

// whether the port found its head related transfer functions, which adds HEADPHONES after STEREO
var bool bHasHeadphones;

// called from Init, before Refresh. the game's page hides the fourth row for the pc graphics options; this one shows it
simulated function UpdateGamePadIndex()
{
    super.UpdateGamePadIndex();
    OptionLabels[3].bHidden = 0;
    Options[3].bHidden = 0;
    Options[3].bDisabled = 0;
    Options[3].Blurred.bHidden = 0;
    Options[3].BackgroundBlurred.bHidden = 0;
    OptionLeftArrows[3].bHidden = 0;
    OptionLeftArrows[3].bDisabled = 0;
    OptionLeftArrows[3].Blurred.bHidden = 0;
    OptionRightArrows[3].bHidden = 0;
    OptionRightArrows[3].bDisabled = 0;
    OptionRightArrows[3].Blurred.bHidden = 0;
    // stereo
    OptionDefaults[3] = 0;
    if (ConsoleCommand("PORTAUDIO HRTF") == "1")
    {
        bHasHeadphones = True;
        Options[3].Items[0] = "STEREO";
        Options[3].Items[1] = "HEADPHONES";
        Options[3].Items[2] = "5.1";
        Options[3].Items[3] = "7.1";
    }
    PlaceSpeakersRow();
}

// the row sits where the brightness did, apart from the others and off to one side: it is put one step under the music
// volume row, at the same sides
simulated function PlaceSpeakersRow()
{
    local float Y;

    Y = OptionLabels[2].PosY + (OptionLabels[2].PosY - OptionLabels[1].PosY);
    OptionLabels[3].PosX = OptionLabels[2].PosX;
    OptionLabels[3].PosY = Y;
    Options[3].Blurred.PosX = Options[2].Blurred.PosX;
    Options[3].Blurred.PosY = Y;
    Options[3].Focused.PosX = Options[2].Blurred.PosX;
    Options[3].Focused.PosY = Y;
    Options[3].BackgroundBlurred.PosX = Options[2].BackgroundBlurred.PosX;
    Options[3].BackgroundBlurred.PosY = Y;
    Options[3].BackgroundFocused.PosX = Options[2].BackgroundBlurred.PosX;
    Options[3].BackgroundFocused.PosY = Y;
    OptionLeftArrows[3].Blurred.PosX = OptionLeftArrows[2].Blurred.PosX;
    OptionLeftArrows[3].Blurred.PosY = Y;
    OptionLeftArrows[3].Focused.PosX = OptionLeftArrows[2].Blurred.PosX;
    OptionLeftArrows[3].Focused.PosY = Y;
    OptionRightArrows[3].Blurred.PosX = OptionRightArrows[2].Blurred.PosX;
    OptionRightArrows[3].Blurred.PosY = Y;
    OptionRightArrows[3].Focused.PosX = OptionRightArrows[2].Blurred.PosX;
    OptionRightArrows[3].Focused.PosY = Y;
}

// the speakers as the port's audio has them: audio channels 16 is stereo and 32 is surround, and a low sound quality
// is 5.1 where a high one is 7.1
simulated function Refresh()
{
    super.Refresh();
    if (GetPlayerOwner().GetNumAudioChannels() <= 16)
    {
        if (bHasHeadphones && ConsoleCommand("PORTAUDIO GET") == "1")
            Options[3].Current = 1;
        else
            Options[3].Current = 0;
    }
    else
    {
        // 5.1 or 7.1, after the headphones item when there is one
        if (GetPlayerOwner().GetUseLowQualitySound())
            Options[3].Current = 1;
        else
            Options[3].Current = 2;
        if (bHasHeadphones)
            Options[3].Current++;
    }
    PreviousSettings[3] = Options[3].Current;
}

// Mode is the row's item: stereo, headphones (when the port has them), 5.1, 7.1. headphones apply at once, the rest when
// the game next starts.
simulated function SetSpeakers(int Mode)
{
    // without the headphones item the row is stereo, 5.1, 7.1: the same as the full list with the second one left out
    if (!bHasHeadphones && Mode > 0)
        Mode++;
    if (Mode <= 1)
    {
        GetPlayerOwner().SetNumAudioChannels(16);
        if (Mode == 1)
            ConsoleCommand("PORTAUDIO HEADPHONES 1");
        else
            ConsoleCommand("PORTAUDIO HEADPHONES 0");
    }
    else
    {
        GetPlayerOwner().SetUseLowQualitySound(Mode == 2);
        GetPlayerOwner().SetNumAudioChannels(32);
        ConsoleCommand("PORTAUDIO HEADPHONES 0");
    }
    GetPlayerOwner().SaveAudioConfig();
}

simulated function Apply()
{
    local int i;

    for (i = 0; i < NUM_OPTIONS; ++i)
    {
        if (Options[i].Current == PreviousSettings[i])
            continue;
        PreviousSettings[i] = Options[i].Current;
        switch (i)
        {
            case 0:
                ConsoleCommand("set ini:Engine.Engine.AudioDevice VoiceVolume" @ float(Options[i].Current) / 10.f);
                break;
            case 1:
                ConsoleCommand("set ini:Engine.Engine.AudioDevice SoundVolume" @ float(Options[i].Current) / 10.f);
                break;
            case 2:
                ConsoleCommand("set ini:Engine.Engine.AudioDevice MusicVolume" @ float(Options[i].Current) / 10.f);
                break;
            case 3:
                SetSpeakers(Options[i].Current);
                break;
        }
    }
    HideAButton(1);
}

defaultproperties
{
    OptionLabels[3]=(Text="SPEAKERS")
    Options[3]=(Items=("STEREO","5.1","7.1"))
}
