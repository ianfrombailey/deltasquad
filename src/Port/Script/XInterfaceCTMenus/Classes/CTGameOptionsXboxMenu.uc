// adds the port's frame interpolation to the game options menu, under the game's own options. it applies as soon as it
// changes and is hidden where the backend has none.
extend class CTGameOptionsXboxMenu;

var() MenuText InterpLabel;
var() MenuButtonEnum InterpOption;
var() MenuButtonSprite InterpLeftArrow;
var() MenuButtonSprite InterpRightArrow;

// called from Init (the class has none of its own, and an extended class can only add functions): the row shows the
// saved value, or goes away
simulated function UpdateGamePadIndex()
{
    super.UpdateGamePadIndex();
    if (ConsoleCommand("PORTVIDEO INTERPOLATION") != "1")
    {
        InterpLabel.bHidden = 1;
        InterpOption.bHidden = 1;
        InterpOption.bDisabled = 1;
        InterpOption.Blurred.bHidden = 1;
        InterpOption.BackgroundBlurred.bHidden = 1;
        InterpLeftArrow.bHidden = 1;
        InterpLeftArrow.bDisabled = 1;
        InterpLeftArrow.Blurred.bHidden = 1;
        InterpRightArrow.bHidden = 1;
        InterpRightArrow.bDisabled = 1;
        InterpRightArrow.Blurred.bHidden = 1;
        return;
    }
    if (ConsoleCommand("PORTVIDEO GET FrameInterpolation") == "OFF")
        InterpOption.Current = 0;
    else
        InterpOption.Current = 1;
}

simulated function InterpChange()
{
    InterpOption.Current = 1 - InterpOption.Current;
    ConsoleCommand("PORTVIDEO SET FrameInterpolation" @ InterpOption.Items[InterpOption.Current]);
}

defaultproperties
{
    InterpLabel=(MenuFont=Font'OrbitFonts.OrbitBold15',Text="FRAME INTERPOLATION",DrawPivot=DP_MiddleMiddle,PosX=0.2875,PosY=0.608333,ScaleX=1,ScaleY=1,Pass=2,Style="LabelText")
    InterpOption=(Items=("OFF","ON"),Current=1,Blurred=(PosX=0.7125,PosY=0.608333),BackgroundBlurred=(PosX=0.7125,PosY=0.608333,ScaleX=0.32,ScaleY=0.04333),OnLeft="InterpChange",OnRight="InterpChange",Pass=2,Style="ButtonEnumStyle1")
    InterpLeftArrow=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowLeft',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.52875,PosY=0.608333,ScaleX=0.75,ScaleY=0.75),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.9,ScaleY=0.9),bIgnoreController=1,OnSelect="InterpChange",Pass=2)
    InterpRightArrow=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowRight',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.8975,PosY=0.608333,ScaleX=0.75,ScaleY=0.75),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.9,ScaleY=0.9),bIgnoreController=1,OnSelect="InterpChange",Pass=2)
}
