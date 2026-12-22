// adds a VIDEO tab under the pc options menu's other tabs, for the port's video options
extend class CTControlsOptionsPCMenu;

var() MenuButtonText VideoTab;

simulated function VideoSelected()
{
    if (bRemapping)
        return;
    GotoMenuClass("XInterfaceCTMenus.CTVideoOptionsPCMenu");
}

// the sound page with the port's speakers row
simulated function PortSoundSelected()
{
    if (bRemapping)
        return;
    GotoMenuClass("XInterfaceCTMenus.CTPortSoundOptionsPCMenu");
}

defaultproperties
{
    Sound=(OnSelect="PortSoundSelected")
    VideoTab=(Blurred=(Text="VIDEO",DrawPivot=DP_MiddleLeft,PosX=0.05375,PosY=0.4),BackgroundBlurred=(DrawPivot=DP_MiddleLeft,PosX=0.04375,PosY=0.4,ScaleX=0.245,ScaleY=0.04333),OnSelect="VideoSelected",Style="ButtonTextStyle1")
}
