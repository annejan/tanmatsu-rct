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
