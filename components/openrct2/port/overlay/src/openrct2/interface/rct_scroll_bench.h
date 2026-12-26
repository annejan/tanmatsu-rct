// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-only
//
// PC only (tools/host/scroll-bench.sh): what a scrolling view costs. After
// the screenshot command drew its view, the view moves `steps` times by
// (dx, dy) pixels as the engine's own scroll does it: the kept picture moves
// in the buffer and only the uncovered strips are drawn. At the end the
// whole view is drawn again at the last place, and both pictures must be
// equal. Included by interface/Screenshot.cpp (patch_engine.py).
//
//   RCT_SCROLL_BENCH=dx,dy,steps[,mode]     modes: full, old, fullold, check (see below)
#pragma once

#ifndef RCT_TANMATSU

#    include <cstdio>
#    include <cstdlib>
#    include <cstring>
#    include <vector>

#    include "../core/rct_pair.h"
#    include "../paint/rct_paint_bound.h"
#    include "../Game.h"
#    include "../object/MusicObject.h"
#    include "../object/ObjectManager.h"
#    include "../ride/Ride.h"

uint32_t rct_store_pin_skips(); // drawing/rct_store.cpp
extern int32_t gRctPaintMargin; // paint/rct_paint_bound.h

static void RctScrollBench(rct_viewport& viewport, rct_drawpixelinfo& dpi)
{
    // RCT_RIDES: the park's rides and the music files they play, to know
    // which sound files a park needs on the card.
    if (getenv("RCT_RIDES") != nullptr)
    {
        auto& objManager = OpenRCT2::GetContext()->GetObjectManager();
        for (auto& ride : GetRideManager())
        {
            std::printf(
                "ride %d: type %d, status %d, music %s, style %d:", static_cast<int>(ride.id), static_cast<int>(ride.type),
                static_cast<int>(ride.status), (ride.lifecycle_flags & RIDE_LIFECYCLE_MUSIC) ? "on" : "off",
                static_cast<int>(ride.music));
            auto musicObj = static_cast<MusicObject*>(objManager.GetLoadedObject(ObjectType::Music, ride.music));
            for (size_t i = 0; musicObj != nullptr && i < musicObj->GetTrackCount(); i++)
                std::printf(" %s", musicObj->GetTrack(i)->Name.c_str());
            std::printf(" (%s)\n", musicObj != nullptr ? std::string(musicObj->GetIdentifier()).c_str() : "no object");
        }
    }
    const char* text = getenv("RCT_SCROLL_BENCH");
    if (text == nullptr)
        return;
    int dx = 0, dy = 0, steps = 0;
    char mode[16] = "";
    if (sscanf(text, "%d,%d,%d,%15s", &dx, &dy, &steps, mode) < 3)
        return;
    // "full": every step draws the whole view. A mode that ends in "old":
    // without the early test of paint/rct_paint_bound.h, as upstream.
    const bool full = strncmp(mode, "full", 4) == 0;
    const size_t modeLength = strlen(mode);
    gRctPaintFullMargin = modeLength >= 3 && strcmp(mode + modeLength - 3, "old") == 0;
    // "check": at every step the whole view is drawn with the early test of
    // paint/rct_paint_bound.h and without it; both must be equal.
    if (strcmp(mode, "check") == 0)
    {
        const int cw = dpi.width, ch = dpi.height;
        auto checkEngine = std::make_unique<OpenRCT2::Drawing::X8DrawingEngine>(OpenRCT2::GetContext()->GetUiContext());
        dpi.DrawingEngine = checkEngine.get();
        std::vector<uint8_t> bounded(static_cast<size_t>(cw) * ch), first(static_cast<size_t>(cw) * ch);
        size_t different = 0, views = 0, unstable = 0;
        // RCT_PAIR_CHECK: the tested picture is also painted by two threads (core/rct_pair.h).
        const bool pair = getenv("RCT_PAIR_CHECK") != nullptr;
        for (int rotation = 0; rotation < 4; rotation++)
        {
            gCurrentRotation = rotation;
            reset_all_sprite_quadrant_placements();
            const auto start = viewport.viewPos;
            for (int i = 0; i < steps; i++)
            {
                viewport.viewPos.x += dx;
                viewport.viewPos.y += dy;
                // Upstream's own picture is not the same at every draw of
                // one view (a line of pixels at the map's edge changes):
                // it is drawn twice, and only pixels that are equal in
                // both are compared.
                gRctPaintFullMargin = true;
                gRctTwoThreads = false;
                viewport_render(&dpi, &viewport, { { 0, 0 }, { cw, ch } });
                memcpy(first.data(), dpi.bits, first.size());
                gRctPaintFullMargin = false;
                gRctTwoThreads = pair;
                viewport_render(&dpi, &viewport, { { 0, 0 }, { cw, ch } });
                memcpy(bounded.data(), dpi.bits, bounded.size());
                gRctPaintFullMargin = true;
                gRctTwoThreads = false;
                viewport_render(&dpi, &viewport, { { 0, 0 }, { cw, ch } });
                size_t d = 0;
                for (size_t k = 0; k < bounded.size(); k++)
                {
                    if (first[k] != dpi.bits[k])
                    {
                        unstable++;
                        bounded[k] = dpi.bits[k];
                    }
                    d += bounded[k] != dpi.bits[k];
                }
                if (d != 0)
                {
                    int x0 = cw, y0 = ch, x1 = -1, y1 = -1;
                    for (int y = 0; y < ch; y++)
                        for (int x = 0; x < cw; x++)
                            if (bounded[static_cast<size_t>(y) * cw + x] != dpi.bits[static_cast<size_t>(y) * cw + x])
                            {
                                x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
                            }
                    std::printf("  rotation %d step %d: %zu pixels in %d,%d to %d,%d\n", rotation, i, d, x0, y0, x1, y1);
                    if (const char* dump = getenv("RCT_SCROLL_DUMP"))
                    {
                        FILE* f = fopen(dump, "wb");
                        fwrite(bounded.data(), 1, bounded.size(), f);
                        fwrite(dpi.bits, 1, bounded.size(), f);
                        fclose(f);
                    }
                }
                different += d;
                views++;
            }
            viewport.viewPos = start;
        }
        gRctPaintFullMargin = false;
        gRctTwoThreads = pair;
        std::printf(
            "cull check: %zu views, %zu pixels differ (%zu more differ between two draws of upstream's own)\n", views, different,
            unstable);
        std::printf("sprite cache: the head went around a sprite of the other thread %u times\n", rct_store_pin_skips());
        return;
    }
    // RCT_VIEW "x,y": the steps start at this place of the view (the "view"
    // of the badge's status line), to measure a busy part of a park.
    if (const char* at = getenv("RCT_VIEW"))
    {
        int vx = 0, vy = 0;
        if (sscanf(at, "%d,%d", &vx, &vy) == 2)
            viewport.viewPos = { vx, vy };
    }
    const int w = dpi.width, h = dpi.height;
    auto engine = std::make_unique<OpenRCT2::Drawing::X8DrawingEngine>(OpenRCT2::GetContext()->GetUiContext());
    dpi.DrawingEngine = engine.get();
    for (int i = 0; i < steps; i++)
    {
        viewport.viewPos.x += dx;
        viewport.viewPos.y += dy;
        if (full)
        {
            viewport_render(&dpi, &viewport, { { 0, 0 }, { w, h } });
            continue;
        }
        // The kept picture moves against the view.
        for (int row = 0; row < h; row++)
        {
            const int y = dy > 0 ? row : h - 1 - row; // a row is read before it is written
            const int from = y + dy;
            if (from < 0 || from >= h)
                continue;
            uint8_t* dst = dpi.bits + static_cast<size_t>(y) * w;
            const uint8_t* src = dpi.bits + static_cast<size_t>(from) * w;
            if (dx >= 0)
                memmove(dst, src + dx, static_cast<size_t>(w - dx));
            else
                memmove(dst - dx, src, static_cast<size_t>(w + dx));
        }
        int left = 0, right = w;
        if (dx > 0)
        {
            viewport_render(&dpi, &viewport, { { w - dx, 0 }, { w, h } });
            right = w - dx;
        }
        else if (dx < 0)
        {
            viewport_render(&dpi, &viewport, { { 0, 0 }, { -dx, h } });
            left = -dx;
        }
        if (dy > 0)
            viewport_render(&dpi, &viewport, { { left, h - dy }, { right, h } });
        else if (dy < 0)
            viewport_render(&dpi, &viewport, { { left, 0 }, { right, -dy } });
        // "bars": the game also paints the view again under its two
        // see-through toolbars at every step (viewport_shift_pixels).
        if (strcmp(mode, "bars") == 0)
        {
            viewport_render(&dpi, &viewport, { { 0, 0 }, { w, 28 } });
            viewport_render(&dpi, &viewport, { { 0, h - 32 }, { w, h } });
        }
    }
    if (!full && steps > 0)
    {
        std::vector<uint8_t> kept(dpi.bits, dpi.bits + static_cast<size_t>(w) * h);
        viewport_render(&dpi, &viewport, { { 0, 0 }, { w, h } });
        size_t different = 0;
        for (size_t i = 0; i < kept.size(); i++)
            different += kept[i] != dpi.bits[i];
        std::printf("scroll bench: %d steps of %d,%d; %zu pixels differ from a whole redraw\n", steps, dx, dy, different);
        std::printf("scroll bench: the painter looks %d pixels below a rectangle\n", static_cast<int>(gRctPaintMargin));
    }
}

#endif
