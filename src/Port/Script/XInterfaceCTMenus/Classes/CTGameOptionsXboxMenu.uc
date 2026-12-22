// adds the port's frames ahead setting to the game options menu, under the game's own options. it applies as soon as
// it changes and is hidden where the backend has none. under it come the port's field of view, crosshair size and controller
// rumble rows, which apply as soon as they change too.
extend class CTGameOptionsXboxMenu;

var() MenuText FramesAheadLabel;
var() MenuButtonEnum FramesAheadOption;
var() MenuButtonSprite FramesAheadLeftArrow;
var() MenuButtonSprite FramesAheadRightArrow;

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

// called from Init (the class has none of its own, and an extended class can only add functions): the row shows the
// saved value, or goes away
simulated function UpdateGamePadIndex()
{
    super.UpdateGamePadIndex();
    PortSelectValue(0, ConsoleCommand("PORTVIDEO GET FOV"));
    PortSelectValue(1, ConsoleCommand("PORTVIDEO GET CrosshairSize"));
    PortSelectValue(2, ConsoleCommand("PORTVIDEO GET Rumble"));
    if (ConsoleCommand("PORTVIDEO FRAMESAHEAD") != "1")
    {
        FramesAheadLabel.bHidden = 1;
        FramesAheadOption.bHidden = 1;
        FramesAheadOption.bDisabled = 1;
        FramesAheadOption.Blurred.bHidden = 1;
        FramesAheadOption.BackgroundBlurred.bHidden = 1;
        FramesAheadLeftArrow.bHidden = 1;
        FramesAheadLeftArrow.bDisabled = 1;
        FramesAheadLeftArrow.Blurred.bHidden = 1;
        FramesAheadRightArrow.bHidden = 1;
        FramesAheadRightArrow.bDisabled = 1;
        FramesAheadRightArrow.Blurred.bHidden = 1;
        return;
    }
    if (ConsoleCommand("PORTVIDEO GET FramesAhead") == "1")
        FramesAheadOption.Current = 0;
    else
        FramesAheadOption.Current = 1;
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

simulated function FramesAheadChange()
{
    FramesAheadOption.Current = 1 - FramesAheadOption.Current;
    if (FramesAheadOption.Current == 0)
        ConsoleCommand("PORTVIDEO SET FramesAhead 1");
    else
        ConsoleCommand("PORTVIDEO SET FramesAhead 2");
}

defaultproperties
{
    FramesAheadLabel=(MenuFont=Font'OrbitFonts.OrbitBold15',Text="FRAMES AHEAD",DrawPivot=DP_MiddleMiddle,PosX=0.2875,PosY=0.608333,ScaleX=1,ScaleY=1,Pass=2,Style="LabelText")
    FramesAheadOption=(Items=("1 (LOW LAG)","2 (FASTER)"),Current=1,Blurred=(PosX=0.7125,PosY=0.608333),BackgroundBlurred=(PosX=0.7125,PosY=0.608333,ScaleX=0.32,ScaleY=0.04333),OnLeft="FramesAheadChange",OnRight="FramesAheadChange",Pass=2,Style="ButtonEnumStyle1")
    FramesAheadLeftArrow=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowLeft',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.52875,PosY=0.608333,ScaleX=0.75,ScaleY=0.75),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.9,ScaleY=0.9),bIgnoreController=1,OnSelect="FramesAheadChange",Pass=2)
    FramesAheadRightArrow=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowRight',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.8975,PosY=0.608333,ScaleX=0.75,ScaleY=0.75),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.9,ScaleY=0.9),bIgnoreController=1,OnSelect="FramesAheadChange",Pass=2)
    FovLabel=(MenuFont=Font'OrbitFonts.OrbitBold15',Text="FIELD OF VIEW",DrawPivot=DP_MiddleMiddle,PosX=0.2875,PosY=0.666667,ScaleX=1,ScaleY=1,Pass=2,Style="LabelText")
    FovOption=(Items=("70","75","80","85","90","95","100","105","110","115","120"),Current=4,Blurred=(PosX=0.7125,PosY=0.666667),BackgroundBlurred=(PosX=0.7125,PosY=0.666667,ScaleX=0.32,ScaleY=0.04333),OnLeft="FovLeft",OnRight="FovRight",Pass=2,Style="ButtonEnumStyle1")
    FovLeftArrow=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowLeft',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.52875,PosY=0.666667,ScaleX=0.75,ScaleY=0.75),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.9,ScaleY=0.9),bIgnoreController=1,OnSelect="FovLeft",Pass=2)
    FovRightArrow=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowRight',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.8975,PosY=0.666667,ScaleX=0.75,ScaleY=0.75),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.9,ScaleY=0.9),bIgnoreController=1,OnSelect="FovRight",Pass=2)
    CrosshairLabel=(MenuFont=Font'OrbitFonts.OrbitBold15',Text="CROSSHAIR SIZE",DrawPivot=DP_MiddleMiddle,PosX=0.2875,PosY=0.725,ScaleX=1,ScaleY=1,Pass=2,Style="LabelText")
    CrosshairOption=(Items=("50%","75%","100%","125%","150%","200%"),Current=2,Blurred=(PosX=0.7125,PosY=0.725),BackgroundBlurred=(PosX=0.7125,PosY=0.725,ScaleX=0.32,ScaleY=0.04333),OnLeft="CrosshairLeft",OnRight="CrosshairRight",Pass=2,Style="ButtonEnumStyle1")
    CrosshairLeftArrow=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowLeft',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.52875,PosY=0.725,ScaleX=0.75,ScaleY=0.75),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.9,ScaleY=0.9),bIgnoreController=1,OnSelect="CrosshairLeft",Pass=2)
    CrosshairRightArrow=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowRight',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.8975,PosY=0.725,ScaleX=0.75,ScaleY=0.75),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.9,ScaleY=0.9),bIgnoreController=1,OnSelect="CrosshairRight",Pass=2)
    RumbleLabel=(MenuFont=Font'OrbitFonts.OrbitBold15',Text="CONTROLLER RUMBLE",DrawPivot=DP_MiddleMiddle,PosX=0.2875,PosY=0.783333,ScaleX=1,ScaleY=1,Pass=2,Style="LabelText")
    RumbleOption=(Items=("OFF","25%","50%","75%","100%"),Current=4,Blurred=(PosX=0.7125,PosY=0.783333),BackgroundBlurred=(PosX=0.7125,PosY=0.783333,ScaleX=0.32,ScaleY=0.04333),OnLeft="RumbleLeft",OnRight="RumbleRight",Pass=2,Style="ButtonEnumStyle1")
    RumbleLeftArrow=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowLeft',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.52875,PosY=0.783333,ScaleX=0.75,ScaleY=0.75),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.9,ScaleY=0.9),bIgnoreController=1,OnSelect="RumbleLeft",Pass=2)
    RumbleRightArrow=(Blurred=(WidgetTexture=Texture'GUIContent.Menu.CT_ArrowRight',DrawColor=(B=255,G=255,R=255,A=255),DrawPivot=DP_MiddleMiddle,PosX=0.8975,PosY=0.783333,ScaleX=0.75,ScaleY=0.75),Focused=(DrawColor=(B=255,G=255,R=255,A=255),ScaleX=0.9,ScaleY=0.9),bIgnoreController=1,OnSelect="RumbleRight",Pass=2)
}
