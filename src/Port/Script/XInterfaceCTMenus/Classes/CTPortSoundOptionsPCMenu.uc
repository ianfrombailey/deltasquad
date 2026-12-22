// the pc options menu's sound page with the port's speakers row (stereo, 5.1 or 7.1) in place of the game's sound
// quality, 3d sound, eax and audio channels rows, which the port's own audio does not use. those rows are hidden here
// again, and the VIDEO tab is given again: a page's defaults do not carry over what the extended CTSoundOptionsPCMenu sets. the volume rows work as the
// game's do. the speakers are the port's audio's channel count and sound quality, and a change applies when the game next
// starts. the tabs of the other pages open this page (see their PortSoundSelected).
class CTPortSoundOptionsPCMenu extends CTSoundOptionsPCMenu
    transient;

const SPEAKERS_OPTION = 3;

// whether the port found its head related transfer functions, which adds HEADPHONES after STEREO. the headphones apply at
// once; the other speakers when the game next starts.
var bool bHasHeadphones;

simulated function Init(string Args)
{
    super.Init(Args);
    // stereo
    OptionDefaults[SPEAKERS_OPTION] = 0;
    if (ConsoleCommand("PORTAUDIO HRTF") == "1")
    {
        bHasHeadphones = True;
        Options[SPEAKERS_OPTION].Items[0] = "STEREO";
        Options[SPEAKERS_OPTION].Items[1] = "HEADPHONES";
        Options[SPEAKERS_OPTION].Items[2] = "5.1";
        Options[SPEAKERS_OPTION].Items[3] = "7.1";
    }
}

simulated function Refresh()
{
    Options[0].Current = int(GetPlayerOwner().GetVoiceVolume() * 10);
    Options[1].Current = int(GetPlayerOwner().GetSoundVolume() * 10);
    if (!bInMultiplayer)
        Options[2].Current = int(GetPlayerOwner().GetMusicVolume() * 10);
    else
        DisableOption(2);
    // audio channels 16 is stereo and 32 is surround, and a low sound quality is 5.1 where a high one is 7.1
    if (GetPlayerOwner().GetNumAudioChannels() <= 16)
    {
        if (bHasHeadphones && ConsoleCommand("PORTAUDIO GET") == "1")
            Options[SPEAKERS_OPTION].Current = 1;
        else
            Options[SPEAKERS_OPTION].Current = 0;
    }
    else
    {
        // 5.1 or 7.1, after the headphones item when there is one
        if (GetPlayerOwner().GetUseLowQualitySound())
            Options[SPEAKERS_OPTION].Current = 1;
        else
            Options[SPEAKERS_OPTION].Current = 2;
        if (bHasHeadphones)
            Options[SPEAKERS_OPTION].Current++;
    }
}

// Mode is the row's item: stereo, headphones (when the port has them), 5.1, 7.1
simulated function SetSpeakers(int Mode)
{
    // without the headphones item the row is stereo, 5.1, 7.1: the full list with the second one left out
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

simulated function RestoreDefaults()
{
    local int i;

    for (i = 0; i <= SPEAKERS_OPTION; ++i)
    {
        if (i == SPEAKERS_OPTION && Options[i].Current != OptionDefaults[i])
            bRestoreRestart = True;
        Options[i].Current = OptionDefaults[i];
        ChangeOption(i, 0);
    }
}

simulated function ChangeOption(int i, int Delta)
{
    local int NewItem;

    if (i > SPEAKERS_OPTION)
        return;
    NewItem = Options[i].Current + Delta;
    if (NewItem >= Options[i].Items.Length)
    {
        if (Options[i].bNoWrap == 0)
            NewItem = 0;
        else
            NewItem = Options[i].Items.Length - 1;
    }
    else if (NewItem < 0)
    {
        if (Options[i].bNoWrap == 0)
            NewItem = Options[i].Items.Length - 1;
        else
            NewItem = 0;
    }
    Options[i].Current = NewItem;
    switch (i)
    {
        case 0:
            GetPlayerOwner().SetVoiceVolume(float(Options[i].Current) / 10.f);
            GetPlayerOwner().SaveAudioConfig();
            if (Delta != 0)
                GetPlayerOwner().PlaySound(SoundVoice);
            break;
        case 1:
            GetPlayerOwner().SetSoundVolume(float(Options[i].Current) / 10.f);
            GetPlayerOwner().SaveAudioConfig();
            if (Delta != 0)
                GetPlayerOwner().PlaySound(SoundFX);
            break;
        case 2:
            GetPlayerOwner().SetMusicVolume(float(Options[i].Current) / 10.f);
            GetPlayerOwner().SaveAudioConfig();
            break;
        case 3:
            SetSpeakers(Options[i].Current);
            if (Delta != 0 || bRestoreRestart)
            {
                RestartRequired.bHidden = 0;
                bRestoreRestart = False;
            }
            break;
    }
}

defaultproperties
{
    VideoTab=(Blurred=(Text="VIDEO",DrawPivot=DP_MiddleLeft,PosX=0.05375,PosY=0.4),BackgroundBlurred=(DrawPivot=DP_MiddleLeft,PosX=0.04375,PosY=0.4,ScaleX=0.245,ScaleY=0.04333),OnSelect="VideoSelected",Style="ButtonTextStyle1")
    OptionLabels[3]=(bHidden=0,Text="SPEAKERS",PosY=0.24)
    Options[3]=(Items=("STEREO","5.1","7.1"),bHidden=0,bDisabled=0,Blurred=(bHidden=0,PosY=0.24),BackgroundBlurred=(bHidden=0,PosY=0.24))
    OptionLeftArrows[3]=(bHidden=0,bDisabled=0,Blurred=(bHidden=0,PosY=0.24))
    OptionRightArrows[3]=(bHidden=0,bDisabled=0,Blurred=(bHidden=0,PosY=0.24))
    OptionLabels[4]=(bHidden=1)
    Options[4]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1),BackgroundBlurred=(bHidden=1))
    OptionLeftArrows[4]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionRightArrows[4]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionLabels[5]=(bHidden=1)
    Options[5]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1),BackgroundBlurred=(bHidden=1))
    OptionLeftArrows[5]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionRightArrows[5]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionLabels[6]=(bHidden=1)
    Options[6]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1),BackgroundBlurred=(bHidden=1))
    OptionLeftArrows[6]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionRightArrows[6]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
}
