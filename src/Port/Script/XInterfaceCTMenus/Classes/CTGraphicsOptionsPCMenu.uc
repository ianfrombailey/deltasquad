// the pc graphics options without the rows the port's video options own (resolution, vsync, and fsaa, which hangs off
// vsync), the rows below them moved up to close the gap, and a VIDEO tab under the other tabs. the menu's own code
// still sets the hidden rows: the resolution row's one empty item makes its "setres" ask for no size, which the port
// ignores, and vsync and fsaa are only ever set back to what they already are.
extend class CTGraphicsOptionsPCMenu;

var() MenuButtonText VideoTab;

simulated function VideoSelected()
{
    if (Apply.bHidden == 0)
        ApplySelected();
    else
        GotoMenuClass("XInterfaceCTMenus.CTVideoOptionsPCMenu");
}

// the sound page with the port's speakers row
simulated function PortSoundSelected()
{
    if (Apply.bHidden == 0)
        ApplySelected();
    else
        GotoMenuClass("XInterfaceCTMenus.CTPortSoundOptionsPCMenu");
}

defaultproperties
{
    Sound=(OnSelect="PortSoundSelected")
    VideoTab=(Blurred=(Text="VIDEO",DrawPivot=DP_MiddleLeft,PosX=0.05375,PosY=0.4),BackgroundBlurred=(DrawPivot=DP_MiddleLeft,PosX=0.04375,PosY=0.4,ScaleX=0.245,ScaleY=0.04333),OnSelect="VideoSelected",Style="ButtonTextStyle1")
    OptionLabels[2]=(bHidden=1)
    Options[2]=(Items=(""),Current=0,bHidden=1,bDisabled=1,Blurred=(bHidden=1),BackgroundBlurred=(bHidden=1))
    OptionLeftArrows[2]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionRightArrows[2]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionLabels[10]=(bHidden=1)
    Options[10]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1),BackgroundBlurred=(bHidden=1))
    OptionLeftArrows[10]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionRightArrows[10]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionLabels[11]=(bHidden=1)
    Options[11]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1),BackgroundBlurred=(bHidden=1))
    OptionLeftArrows[11]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionRightArrows[11]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1))
    OptionLabels[3]=(PosY=0.24)
    Options[3]=(Blurred=(PosY=0.24),BackgroundBlurred=(PosY=0.24))
    OptionLeftArrows[3]=(Blurred=(PosY=0.24))
    OptionRightArrows[3]=(Blurred=(PosY=0.24))
    OptionLabels[4]=(PosY=0.28)
    Options[4]=(Blurred=(PosY=0.28),BackgroundBlurred=(PosY=0.28))
    OptionLeftArrows[4]=(Blurred=(PosY=0.28))
    OptionRightArrows[4]=(Blurred=(PosY=0.28))
    OptionLabels[5]=(PosY=0.32)
    Options[5]=(Blurred=(PosY=0.32),BackgroundBlurred=(PosY=0.32))
    OptionLeftArrows[5]=(Blurred=(PosY=0.32))
    OptionRightArrows[5]=(Blurred=(PosY=0.32))
    OptionLabels[6]=(PosY=0.36)
    Options[6]=(Blurred=(PosY=0.36),BackgroundBlurred=(PosY=0.36))
    OptionLeftArrows[6]=(Blurred=(PosY=0.36))
    OptionRightArrows[6]=(Blurred=(PosY=0.36))
    OptionLabels[7]=(PosY=0.4)
    Options[7]=(Blurred=(PosY=0.4),BackgroundBlurred=(PosY=0.4))
    OptionLeftArrows[7]=(Blurred=(PosY=0.4))
    OptionRightArrows[7]=(Blurred=(PosY=0.4))
    OptionLabels[8]=(PosY=0.44)
    Options[8]=(Blurred=(PosY=0.44),BackgroundBlurred=(PosY=0.44))
    OptionLeftArrows[8]=(Blurred=(PosY=0.44))
    OptionRightArrows[8]=(Blurred=(PosY=0.44))
    OptionLabels[9]=(PosY=0.48)
    Options[9]=(Blurred=(PosY=0.48),BackgroundBlurred=(PosY=0.48))
    OptionLeftArrows[9]=(Blurred=(PosY=0.48))
    OptionRightArrows[9]=(Blurred=(PosY=0.48))
}
