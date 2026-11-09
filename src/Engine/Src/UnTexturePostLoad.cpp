#include "EngineClasses.h"

// 0x0005ec4f. paletted textures with no palette get a grey ramp; other formats drop theirs.
void UTexture::PostLoad()
{
    UObject::PostLoad();

    if (Format == 0)
    {
        if (!Palette)
        {
            Palette = new(GetOuter(), NAME_None, 0) UPalette;
            for (INT i = 0; i < 0x100; i++)
                Palette->Colors.AddItem(FColor(i, i, i, 0));
        }
    }
    else if (Palette)
    {
        Palette = nullptr;
    }

    UClamp = UClamp < 0 ? 0 : (UClamp < USize ? UClamp : USize);
    VClamp = VClamp < 0 ? 0 : (VClamp < VSize ? VClamp : VSize);
    __LastUpdateTime[0] = 0;
    __LastUpdateTime[1] = 0;
    Accumulator = 0.f;
    if (AnimNext)
        DontCache = 1;
}
