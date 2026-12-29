#include "../code/cgame/cg_zoom_overlay.h"

#include <cstdio>
#include <cstring>

#define CHECK(test) do { if (!(test)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #test); return 1; } } while (0)

int main()
{
    char name[64];

    // Stock item artwork has priority, regardless of optional custom artwork.
    CHECK(CG_SelectZoomOverlay("Spy Camera", 0, true) == ZoomOverlayType::SpyCamera);
    CHECK(CG_SelectZoomOverlay("binoculars", 0, true) == ZoomOverlayType::Binoculars);
    CHECK(CG_SelectZoomOverlay("KAR98 - Sniper", 20, true) == ZoomOverlayType::Kar98);
    CHECK(CG_SelectZoomOverlay("KAR98 - Sniper", 0, false) == ZoomOverlayType::None);

    // An ordinary scoped weapon retains the generic overlay when art is absent.
    CHECK(CG_SelectZoomOverlay("Springfield '03 Sniper", 20, false) == ZoomOverlayType::Generic);
    CHECK(CG_SelectZoomOverlay("Custom Scope", 20, true) == ZoomOverlayType::Custom);
    CHECK(CG_SelectZoomOverlay("Custom Scope", 20, false) == ZoomOverlayType::Generic);
    CHECK(CG_SelectZoomOverlay("Custom Scope", 31, true) == ZoomOverlayType::None);

    CHECK(CG_BuildZoomOverlayName("Custom Scope", name, sizeof(name)));
    CHECK(std::strcmp(name, "textures/hud/zoom_custom_scope") == 0);
    CHECK(CG_BuildZoomOverlayName("A/B .. C", name, sizeof(name)));
    CHECK(std::strcmp(name, "textures/hud/zoom_a_b_c") == 0);
    CHECK(!CG_BuildZoomOverlayName("...", name, sizeof(name)));
    CHECK(!CG_BuildZoomOverlayName("Custom Scope", name, 12));
    CHECK(!CG_BuildZoomOverlayName("An item name far too long to fit within the shader name limit", name, sizeof(name)));
}
