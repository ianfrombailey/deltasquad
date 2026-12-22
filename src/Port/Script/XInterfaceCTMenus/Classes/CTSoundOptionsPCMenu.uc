// adds a VIDEO tab under the pc options menu's other tabs, for the port's video options. the sound quality, 3d sound,
// eax and audio channels rows are hidden: the port mixes in software with its own reverb, so they change nothing. the
// tabs open CTPortSoundOptionsPCMenu instead of this page, which adds the speakers row.
extend class CTSoundOptionsPCMenu;

var() MenuButtonText VideoTab;

simulated function VideoSelected()
{
    GotoMenuClass("XInterfaceCTMenus.CTVideoOptionsPCMenu");
}

defaultproperties
{
    VideoTab=(Blurred=(Text="VIDEO",DrawPivot=DP_MiddleLeft,PosX=0.05375,PosY=0.4),BackgroundBlurred=(DrawPivot=DP_MiddleLeft,PosX=0.04375,PosY=0.4,ScaleX=0.245,ScaleY=0.04333),OnSelect="VideoSelected",Style="ButtonTextStyle1")
    OptionLabels[4]=(bHidden=1)
    Options[4]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1),BackgroundBlurred=(bHidden=1))
    OptionLeftArrows[4]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionRightArrows[4]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionApplyRestartRequired[4]=0
    OptionLabels[5]=(bHidden=1)
    Options[5]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1),BackgroundBlurred=(bHidden=1))
    OptionLeftArrows[5]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionRightArrows[5]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionApplyRestartRequired[5]=0
    OptionLabels[3]=(bHidden=1)
    Options[3]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1),BackgroundBlurred=(bHidden=1))
    OptionLeftArrows[3]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionRightArrows[3]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionApplyRestartRequired[3]=0
    OptionLabels[6]=(bHidden=1)
    Options[6]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1),BackgroundBlurred=(bHidden=1))
    OptionLeftArrows[6]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionRightArrows[6]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionApplyRestartRequired[6]=0
}
