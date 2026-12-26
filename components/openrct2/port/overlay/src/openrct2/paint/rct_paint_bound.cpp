// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-only

#include "rct_paint_bound.h"

#include "../config/Config.h"
#include "../interface/Viewport.h"
#include "../Game.h"
#include "../OpenRCT2.h"
#include "../world/Entity.h"
#include "../world/Map.h"
#include "../world/Sprite.h"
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

int32_t gRctPaintMargin = 2128;
bool gRctPaintUpstreamRows = false;

namespace
{
    constexpr int32_t kFullMargin = 2128;
    // Above the highest element and the highest entity. Measured with
    // tools/host/scroll-check.sh and RCT_BOUND_LESS: 1,920 views of three
    // parks are equal to upstream's down to 64 pixels above the highest
    // element and differ in 7 pixels at 32. Six rows of tiles more than
    // that are kept here: the cost of a row is small against the 53 rows
    // that a park of middle height saves.
    constexpr int32_t kElementPad = 96 + 192;
    constexpr int32_t kEntityPad = 192 + 192;
    // Game updates without an action before the walk: half a second.
    constexpr uint32_t kCalmTicks = 20;

    bool _valid = false;
    uint32_t _staleTick = 0;
    int32_t _elementTop = 0;
    int32_t _entityTop = 0;
    uint8_t _screenFlags = 0xFF;

    void Walk()
    {
        int32_t top = 0;
        tile_element_iterator it;
        tile_element_iterator_begin(&it);
        while (tile_element_iterator_next(&it))
        {
            top = std::max(top, it.element->GetClearanceZ());
            if (it.element->GetType() == TILE_ELEMENT_TYPE_SURFACE)
                top = std::max<int32_t>(top, it.element->AsSurface()->GetWaterHeight());
        }
        _elementTop = top;
        int32_t entityTop = 0;
        for (int32_t i = 0; i < MAX_ENTITIES; i++)
        {
            const auto* entity = GetEntity(i);
            if (entity != nullptr && entity->x != LOCATION_NULL)
                entityTop = std::max<int32_t>(entityTop, entity->z);
        }
        _entityTop = entityTop;
    }
} // namespace

void RctPaintBoundStale()
{
    _valid = false;
    _staleTick = gCurrentTicks;
    gRctPaintMargin = kFullMargin;
}

void RctPaintBoundEntity(int32_t z)
{
    if (z > _entityTop)
    {
        _entityTop = z;
        if (gRctPaintMargin < z + kEntityPad)
            gRctPaintMargin = std::min(kFullMargin, z + kEntityPad);
    }
}

void RctPaintBoundRefresh()
{
    if (gScreenFlags != _screenFlags)
    {
        _screenFlags = gScreenFlags;
        RctPaintBoundStale();
    }
    if (gRctPaintFullMargin || gRctPaintUpstreamRows || gScreenFlags != SCREEN_FLAGS_PLAYING
        || (gConfigGeneral.virtual_floor_style != VirtualFloorStyles::Off && virtual_floor_is_enabled()))
    {
        gRctPaintMargin = kFullMargin;
        return;
    }
    if (!_valid)
    {
        bool calm = gCurrentTicks - _staleTick >= kCalmTicks; // also true after a load set the clock back
#ifndef RCT_TANMATSU
        calm = calm || getenv("RCT_BOUND_NOW") != nullptr; // PC tests draw without game updates
#endif
        if (!calm)
            return;
        Walk();
        _valid = true;
    }
    int32_t top = _elementTop + kElementPad;
    // The arrow of a track under construction floats at the next piece's height.
    if (gMapSelectFlags & MAP_SELECT_FLAG_ENABLE_ARROW)
        top = std::max(top, gMapSelectArrowPosition.z + kEntityPad);
    top = std::max(top, _entityTop + kEntityPad);
#ifndef RCT_TANMATSU
    // PC tests: a value that is too small must show in the comparison.
    if (const char* less = getenv("RCT_BOUND_LESS"))
        top -= atoi(less);
#endif
    gRctPaintMargin = std::min(kFullMargin, top);
}
