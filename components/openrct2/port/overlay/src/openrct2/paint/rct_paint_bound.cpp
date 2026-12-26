// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-only

#include "rct_paint_bound.h"

#include "../config/Config.h"
#include "../interface/Viewport.h"
#include "../world/Map.h"
#include "../world/Surface.h"
#include "../world/TileElement.h"
#include "Paint.h"
#include "VirtualFloor.h"

#include <algorithm>
#include <cstdlib>

bool gRctPaintFullMargin = false;

namespace
{
    // Below a tile's lowest height: upstream's 52 pixels (half a tile and
    // what hangs under it) and a row of tiles. tools/host/scroll-check.sh
    // tries smaller values to show how much room this leaves.
    constexpr int32_t kBelowPad = 52 + 32;

#ifndef RCT_TANMATSU
    const char* const kPadText = getenv("RCT_PAINT_PAD");
#endif

    int32_t BelowPad()
    {
#ifndef RCT_TANMATSU
        if (kPadText != nullptr)
            return atoi(kPadText);
#endif
        return kBelowPad;
    }
} // namespace

// Each test below is one of sub_68B3FB(), in its order. Where that function
// goes on to paint (or where this file does not follow it), the answer is
// "not culled" and upstream decides.
bool RctPaintTileCulled(const paint_session* session, const CoordsXY& tile)
{
    if (gRctPaintFullMargin)
        return false;
    if ((session->ViewFlags & VIEWPORT_FLAG_CLIP_VIEW) != 0)
        return false;
    // The little arrow of a path under construction is painted before the tests.
    if ((gMapSelectFlags & MAP_SELECT_FLAG_ENABLE_ARROW) && tile.x == gMapSelectArrowPosition.x
        && tile.y == gMapSelectArrowPosition.y)
        return false;
    const TileElement* element = map_get_first_element_at(tile);
    if (element == nullptr)
        return true;

    int32_t x = tile.x, y = tile.y;
    switch (session->CurrentRotation)
    {
        case 1:
            x += 32;
            break;
        case 2:
            x += 32;
            y += 32;
            break;
        case 3:
            y += 32;
            break;
        default:
            break;
    }
    const int32_t screenMinY = translate_3d_to_2d_with_z(session->CurrentRotation, { x, y, 0 }).y;
    const rct_drawpixelinfo& dpi = session->DPI;
    if (screenMinY + 52 <= dpi.y)
        return true;

    uint16_t maxHeight = 0;
    int32_t lowest = 255;
    do
    {
        maxHeight = std::max(maxHeight, static_cast<uint16_t>(element->GetClearanceZ()));
        lowest = std::min<int32_t>(lowest, element->base_height);
    } while (!(element++)->IsLastForTile());
    element--;
    if (element->GetType() == TILE_ELEMENT_TYPE_SURFACE && (element->AsSurface()->GetWaterHeight() > 0))
    {
        maxHeight = element->AsSurface()->GetWaterHeight();
    }
    bool floor = false;
    if (gConfigGeneral.virtual_floor_style != VirtualFloorStyles::Off && virtual_floor_tile_is_floor(tile))
    {
        maxHeight = std::max(maxHeight, virtual_floor_get_height());
        floor = true;
    }
    if (screenMinY - (maxHeight + 32) >= dpi.y + dpi.height)
        return true;

    // Not upstream's: the tile is all above the rectangle. Upstream tests
    // the tile's place at height 0 against the rectangle's top (the 52
    // above), so on land at a height of 200 pixels it paints six rows of
    // tiles that end above the rectangle; for a strip of 24 pixels those
    // are most of the tiles. The lowest thing a tile draws is its lowest
    // element, or the foot of the wall of earth down to a lower tile next
    // to it.
    if (floor)
        return false;
    static constexpr CoordsXY kNext[] = { { 32, 0 }, { -32, 0 }, { 0, 32 }, { 0, -32 } };
    for (const auto& next : kNext)
    {
        const auto* surface = map_get_surface_element_at(tile + next);
        if (surface == nullptr)
            return false;
        lowest = std::min<int32_t>(lowest, surface->base_height);
    }
    return screenMinY - lowest * COORDS_Z_STEP + BelowPad() <= dpi.y;
}
