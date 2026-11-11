// adds the port's video options to the game's options menu, between sound / graphics and controller options
extend class CTOptionsXboxMenu;

var() MenuButtonText VideoOptions;

simulated function VideoOptionsSelected()
{
    CallMenuClass("XInterfaceCTMenus.CTVideoOptionsMenu");
}

defaultproperties
{
    Options[1]=(Blurred=(PosY=0.43),BackgroundBlurred=(PosY=0.43))
    Options[2]=(Blurred=(PosY=0.51),BackgroundBlurred=(PosY=0.51))
    Options[3]=(Blurred=(PosY=0.67),BackgroundBlurred=(PosY=0.67))
    VideoOptions=(Blurred=(Text="VIDEO OPTIONS",PosX=0.5,PosY=0.59),BackgroundBlurred=(PosX=0.5,PosY=0.59,ScaleX=0.6125,ScaleY=0.04333),OnSelect="VideoOptionsSelected",Style="ButtonTextStyle1")
}
