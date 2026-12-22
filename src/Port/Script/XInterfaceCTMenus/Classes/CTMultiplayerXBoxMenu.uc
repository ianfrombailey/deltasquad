// the port has no online play yet, so the multiplayer menu keeps only the offline entries: splitscreen, customize and
// profiles. system link and xbox live are gone and the rows below them move up into their places. the menu's own Init
// still focuses the first row and tightens the border by one row, so the first row has to be one that stays, and the
// border is tightened by the two rows removed here. the two buttons left over at the bottom are hidden.
extend class CTMultiplayerXBoxMenu;

defaultproperties
{
    bShowGamertag=False
    HostText=(bHidden=1)
    Border=(PosY=0.565,ScaleY=0.29668)
    MenuOptions[0]=(Blurred=(Text="SPLITSCREEN"),OnSelect="SplitScreenSelected")
    MenuOptions[1]=(Blurred=(Text="CUSTOMIZE"),OnSelect="CustomizeSelected")
    MenuOptions[2]=(Blurred=(Text="PROFILES"),OnSelect="ProfilesSelected")
    MenuOptions[3]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1),BackgroundBlurred=(bHidden=1))
    MenuOptions[4]=(bHidden=1,bDisabled=1,Blurred=(bHidden=1),BackgroundBlurred=(bHidden=1))
}
