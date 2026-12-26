// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-only
//
// Small things that the port adds to the engine itself (patch_engine.py puts
// their use in upstream's files).
#pragma once

#include <chrono>
#include <cstdint>

// How long the engine's updates and its drawing took, summed since the start.
// The port's drawing engine reads them for the log (Context.cpp counts).
struct RctPortCounts
{
    uint64_t updateUs;
    uint64_t drawUs;
    uint32_t updates;
    uint32_t frames;
};
inline RctPortCounts gRctPortCounts;

inline int64_t RctPortTimeUs()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// While true, a directory scan does not ask for each file's size and date
// (core/FileScanner.cpp). On the card that question reads the directory from
// its start for every file. The index files are checked by the count and the
// names of the files alone.
inline bool gRctLightScan = false;

// True while the list of objects (objects.idx) is made: no object reads its
// sprites then (object/ObjectRepository.cpp, object/ObjectFactory.cpp).
inline bool gRctIndexing = false;
