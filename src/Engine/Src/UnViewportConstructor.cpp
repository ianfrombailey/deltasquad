#include "EngineClasses.h"
#include "UnEngineGlobals.h"

// 0x000afb19
UViewport::UViewport()
{
    UClient* Client = static_cast<UClient*>(GetOuter());
    Client->Viewports.AddItem(this);

    UClass* CanvasClass = StaticLoadClass(UCanvas::StaticClass(), nullptr, TEXT("ini:Engine.Engine.Canvas"), nullptr, LOAD_NoFail, nullptr);
    Canvas = CastChecked<UCanvas>(StaticConstructObject(CanvasClass));
    Canvas->Init(this);

    UClass* InputClass = StaticLoadClass(UInput::StaticClass(), nullptr, TEXT("ini:Engine.Engine.Input"), nullptr, LOAD_NoFail, nullptr);
    Input = static_cast<UInput*>(StaticConstructObject(InputClass));

    bRefRast = 0;
    LockTime = GUnknown462110;
    LastUpdateTime = GUnknown462110;
    ColorBytes = 4;
    CinematicsMode = 0;
    CinematicsRatio = 1.66f;
    Unknown7C = 0;
    GamePadIndex = 0;
    Unknown8C = 0;
    Unknown88 = 0;
    ScaleX = 1.f;
    ScaleY = 1.f;
    Unknown11C = 0;
    Unknown120 = 1;

    InteractionMaster = Client->InteractionMaster;
    if (InteractionMaster)
    {
        Console = Cast<UConsole>(InteractionMaster->Console);
        InteractionMaster->eventAddInteraction(TEXT("ini:Engine.Engine.DefaultPlayerMenu"), this);
    }
    NoHUDArms = 0;
}
