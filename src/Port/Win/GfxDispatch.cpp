// the windows graphics: Direct3D 11 and Vulkan are both built in, and the player's render device setting picks the one
// every port::gfx call goes to. the choice is made once, before the window opens (SelectBackend), so a change in the
// video options takes effect at the next start.
//
// this file must not include Core.h or windows headers; it only forwards.
#include <cctype>
#include <cstdlib>
#include <string>
#include "PortGfx.h"

namespace port::gfx {

// the backends define the same functions, each in its own namespace
namespace d3d11 {
#define GFX_API(R, N, P, A) R N P;
#include "GfxApi.inc"
#undef GFX_API
}
namespace vulkan {
#define GFX_API(R, N, P, A) R N P;
#include "GfxApi.inc"
#undef GFX_API
}

namespace {

bool GUseVulkan = true;
bool GChosen = false;

bool IsVulkanName(const char* Name)
{
    std::string Text;
    for (; Name && *Name; Name++)
        Text += static_cast<char>(std::toupper(static_cast<unsigned char>(*Name)));
    // anything but a name for Direct3D 11 is Vulkan, the default
    return !(Text == "D3D11" || Text == "DX11" || Text == "DIRECTX 11" || Text == "DIRECTX11" || Text == "DIRECT3D 11");
}

}

void SelectBackend(const char* name)
{
    if (GChosen)
        return;
    GChosen = true;
    // DELTASQUAD_GFX=D3D11 or VULKAN overrides the setting, for trying the other one without the menu
    const char* Override = std::getenv("DELTASQUAD_GFX");
    GUseVulkan = IsVulkanName(Override && *Override ? Override : name);
}

const char* BackendName()
{
    return GUseVulkan ? "VULKAN" : "DIRECTX 11";
}

#define GFX_API(R, N, P, A) R N P { return GUseVulkan ? vulkan::N A : d3d11::N A; }
#include "GfxApi.inc"
#undef GFX_API

}
