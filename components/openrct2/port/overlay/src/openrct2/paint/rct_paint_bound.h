// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-only
//
// The painter looks at every tile down to 2,128 pixels below a drawn
// rectangle (the highest thing a map can hold), and drops most of them
// again: a tile whose highest element does not reach the rectangle is not
// painted. Upstream finds that out after it prepared the tile (support
// heights of nine segments, tunnels, the place). For a strip of 24 pixels
// that a scrolling view uncovers, 67 rows of tiles are prepared to paint
// two or three.
//
// RctPaintTileCulled() is upstream's own test (sub_68B3FB() in
// tile_element/Paint.TileElement.cpp), asked before anything is prepared,
// and one test more: a tile on high land that ends above the rectangle.
// Upstream paints those (it tests the tile's place at height 0), and for a
// strip they are most of the work.
#pragma once

#include "../world/Location.hpp"

struct paint_session;

// True: upstream paints nothing of this tile for the session's rectangle.
bool RctPaintTileCulled(const paint_session* session, const CoordsXY& tile);
// PC tests: true is upstream's order (never culled here).
extern bool gRctPaintFullMargin;

// How far below a rectangle the painter looks, in pixels. Upstream looks
// 2,128 pixels down for every rectangle: the highest thing any map can
// hold. A park whose highest thing is at 300 needs a fifth of those rows
// of tiles, and each row costs map and entity look-ups in PSRAM. The value
// follows the park: the highest tile element and the highest entity, found
// by a walk over all of them. While that walk is out of date the value is
// upstream's 2,128:
//   - after a game action (anything the player builds, removes or sets,
//     ghosts of things being placed too), until 20 game updates passed
//     without one;
//   - outside a park in play (title screen, editors);
//   - while the virtual floor shows.
// An entity that moves above the value raises it at once.
extern int32_t gRctPaintMargin;
// Tests: true keeps upstream's 2,128 (the script's "rows upstream").
extern bool gRctPaintUpstreamRows;
void RctPaintBoundStale();           // the map may have changed
void RctPaintBoundEntity(int32_t z); // an entity is at this height now
void RctPaintBoundRefresh();         // before a view is painted, on the game's thread
