// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-only
//
// Two threads for the painter. Upstream paints a view's columns on a pool
// with a thread for every processor (core/JobPool, which the port replaced
// by a plain loop). Here it is one helper beside the calling thread: on the
// badge a task on the other core that the app keeps (rct_host_both()), on a
// PC a std::thread, so that the PC build tests the same code.
#pragma once

// One thread or two. Changed between pictures only.
extern bool gRctTwoThreads;

// work(arg, 1) on the helper and work(arg, 0) here; returns when both are
// done. With one thread: work(arg, 0) only, so the work must be a loop that
// takes what is left (an atomic counter). Not to be called from the helper.
void RctPairRun(void (*work)(void* arg, int part), void* arg);

// 1 on the helper thread, 0 on every other thread.
int RctPairSelf();
