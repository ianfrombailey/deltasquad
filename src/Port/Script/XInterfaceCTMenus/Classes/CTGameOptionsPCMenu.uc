// adds a VIDEO tab under the pc options menu's other tabs, for the port's video options, and the port's own game rows under
// the game's nine: field of view, crosshair size and controller rumble. the rows apply as soon as they change, as the game's
// own rows do, and keep their value in the video settings through the same PORTVIDEO console commands the video page uses.
extend class CTGameOptionsPCMenu;

var() MenuButtonText VideoTab;

var() MenuText FovLabel;
var() MenuButtonEnum FovOption;
var() MenuButtonSprite FovLeftArrow;
var() MenuButtonSprite FovRightArrow;

var() MenuText CrosshairLabel;
var() MenuButtonEnum CrosshairOption;
var() MenuButtonSprite CrosshairLeftArrow;
var() MenuButtonSprite CrosshairRightArrow;

var() MenuText RumbleLabel;
var() MenuButtonEnum RumbleOption;
var() MenuButtonSprite RumbleLeftArrow;
var() MenuButtonSprite RumbleRightArrow;

simulated function VideoSelected()
{
    GotoMenuClass("XInterfaceCTMenus.CTVideoOptionsPCMenu");
}

// the sound page with the port's speakers row
simulated function PortSoundSelected()
{
    GotoMenuClass("XInterfaceCTMenus.CTPortSoundOptionsPCMenu");
}

// the page has no Init hook an extension can reach, so the rows take their saved values here: the menu calls this on a page
// just before its Init
simulated event TransferTransientElements(Menu M)
{
    super.TransferTransientElements(M);
    PortSelectValue(0, ConsoleCommand("PORTVIDEO GET FOV"));
    PortSelectValue(1, ConsoleCommand("PORTVIDEO GET CrosshairSize"));
    PortSelectValue(2, ConsoleCommand("PORTVIDEO GET Rumble"));
}

// picks the item of a port row (0 field of view, 1 crosshair size, 2 rumble) that reads Value, leaving the choice alone when none does
simulated function PortSelectValue(int Row, string Value)
{
    local int J;

    switch (Row)
    {
        case 0:
            for (J = 0; J < FovOption.Items.Length; J++)
                if (FovOption.Items[J] ~= Value)
                    FovOption.Current = J;
            break;
        case 1:
            for (J = 0; J < CrosshairOption.Items.Length; J++)
                if (CrosshairOption.Items[J] ~= Value)
                    CrosshairOption.Current = J;
            break;
        case 2:
            for (J = 0; J < RumbleOption.Items.Length; J++)
                if (RumbleOption.Items[J] ~= Value)
                    RumbleOption.Current = J;
            break;
    }
}

// one step along a port row, wrapping at the ends, then the new value is sent to the port
simulated function PortStep(int Row, int Delta)
{
    local int NewItem;

    switch (Row)
    {
        case 0:
            NewItem = FovOption.Current + Delta;
            if (NewItem >= FovOption.Items.Length)
                NewItem = 0;
            else if (NewItem < 0)
                NewItem = FovOption.Items.Length - 1;
            FovOption.Current = NewItem;
            ConsoleCommand("PORTVIDEO SET FOV" @ FovOption.Items[NewItem]);
            break;
        case 1:
            NewItem = CrosshairOption.Current + Delta;
            if (NewItem >= CrosshairOption.Items.Length)
                NewItem = 0;
            else if (NewItem < 0)
                NewItem = CrosshairOption.Items.Length - 1;
            CrosshairOption.Current = NewItem;
            ConsoleCommand("PORTVIDEO SET CrosshairSize" @ CrosshairOption.Items[NewItem]);
            break;
        case 2:
            NewItem = RumbleOption.Current + Delta;
            if (NewItem >= RumbleOption.Items.Length)
                NewItem = 0;
            else if (NewItem < 0)
                NewItem = RumbleOption.Items.Length - 1;
            RumbleOption.Current = NewItem;
            ConsoleCommand("PORTVIDEO SET Rumble" @ RumbleOption.Items[NewItem]);
            // a short buzz to feel the new strength
            if (NewItem > 0)
                ConsoleCommand("SetRumbleFX PAD=0 LI=1 LT=0.2 RI=1 RT=0.2");
            break;
    }
}

simulated function FovLeft()
{
    PortStep(0, -1);
}

simulated function FovRight()
{
    PortStep(0, 1);
}

simulated function CrosshairLeft()
{
    PortStep(1, -1);
}

simulated function CrosshairRight()
{
    PortStep(1, 1);
}

simulated function RumbleLeft()
{
    PortStep(2, -1);
}

simulated function RumbleRight()
{
    PortStep(2, 1);
}

defaultproperties
{
    Sound=(OnSelect="PortSoundSelected")
    VideoTab=(Blurred=(Text="VIDEO",DrawPivot=DP_MiddleLeft,PosX=0.05375,PosY=0.4),BackgroundBlurred=(DrawPivot=DP_MiddleLeft,PosX=0.04375,PosY=0.4,ScaleX=0.245,ScaleY=0.04333),OnSelect="VideoSelected",Style="ButtonTextStyle1")
    FovLabel=(MenuFont=Font'OrbitFonts.OrbitBold15',Text="FIELD OF VIEW",DrawPivot=DP_MiddleLeft,PosX=0.34,PosY=0.48,ScaleX=0.6,ScaleY=0.6,Pass=2,Style="LabelText")
    FovOption=(Items=("70","75","80","85","90","95","100","105","110","115","120"),Current=4,Blurred=(PosX=0.77375,PosY=0.48,ScaleX=0.6,ScaleY=0.6),BackgroundBlurred=(PosX=0.77375,PosY=0.48,ScaleX=0.26,ScaleY=0.02666),OnLeft="FovLeft",OnRight="FovRight",Pass=2,Style="ButtonEnumStyle1")
    FovLeftArrow=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowLeft',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.62625,PosY=0.48,ScaleX=0.5,ScaleY=0.5),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.65,ScaleY=0.65),bIgnoreController=1,OnSelect="FovLeft",Pass=2)
    FovRightArrow=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowRight',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.9225,PosY=0.48,ScaleX=0.5,ScaleY=0.5),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.65,ScaleY=0.65),bIgnoreController=1,OnSelect="FovRight",Pass=2)
    CrosshairLabel=(MenuFont=Font'OrbitFonts.OrbitBold15',Text="CROSSHAIR SIZE",DrawPivot=DP_MiddleLeft,PosX=0.34,PosY=0.52,ScaleX=0.6,ScaleY=0.6,Pass=2,Style="LabelText")
    CrosshairOption=(Items=("50%","75%","100%","125%","150%","200%"),Current=2,Blurred=(PosX=0.77375,PosY=0.52,ScaleX=0.6,ScaleY=0.6),BackgroundBlurred=(PosX=0.77375,PosY=0.52,ScaleX=0.26,ScaleY=0.02666),OnLeft="CrosshairLeft",OnRight="CrosshairRight",Pass=2,Style="ButtonEnumStyle1")
    CrosshairLeftArrow=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowLeft',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.62625,PosY=0.52,ScaleX=0.5,ScaleY=0.5),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.65,ScaleY=0.65),bIgnoreController=1,OnSelect="CrosshairLeft",Pass=2)
    CrosshairRightArrow=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowRight',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.9225,PosY=0.52,ScaleX=0.5,ScaleY=0.5),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.65,ScaleY=0.65),bIgnoreController=1,OnSelect="CrosshairRight",Pass=2)
    RumbleLabel=(MenuFont=Font'OrbitFonts.OrbitBold15',Text="CONTROLLER RUMBLE",DrawPivot=DP_MiddleLeft,PosX=0.34,PosY=0.56,ScaleX=0.6,ScaleY=0.6,Pass=2,Style="LabelText")
    RumbleOption=(Items=("OFF","25%","50%","75%","100%"),Current=4,Blurred=(PosX=0.77375,PosY=0.56,ScaleX=0.6,ScaleY=0.6),BackgroundBlurred=(PosX=0.77375,PosY=0.56,ScaleX=0.26,ScaleY=0.02666),OnLeft="RumbleLeft",OnRight="RumbleRight",Pass=2,Style="ButtonEnumStyle1")
    RumbleLeftArrow=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowLeft',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.62625,PosY=0.56,ScaleX=0.5,ScaleY=0.5),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.65,ScaleY=0.65),bIgnoreController=1,OnSelect="RumbleLeft",Pass=2)
    RumbleRightArrow=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowRight',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.9225,PosY=0.56,ScaleX=0.5,ScaleY=0.5),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.65,ScaleY=0.65),bIgnoreController=1,OnSelect="RumbleRight",Pass=2)
}
