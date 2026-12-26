// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-only

#include "rct_pair.h"

#ifdef RCT_TANMATSU

extern "C" void rct_host_both(void (*work)(void* arg, int part), void* arg);
extern "C" int rct_host_pair_self(void);

bool gRctTwoThreads = true;

void RctPairRun(void (*work)(void* arg, int part), void* arg)
{
    if (gRctTwoThreads)
        rct_host_both(work, arg);
    else
        work(arg, 0);
}

int RctPairSelf()
{
    return rct_host_pair_self();
}

#else

#    include <condition_variable>
#    include <cstdlib>
#    include <mutex>
#    include <thread>

// The PC build: one thread unless RCT_THREADS=2 (tools/host/pair-check.sh).
bool gRctTwoThreads = getenv("RCT_THREADS") != nullptr && atoi(getenv("RCT_THREADS")) == 2;

namespace
{
    // Never destroyed: the helper still waits on them when the program ends.
    std::mutex& _mutex = *new std::mutex;
    std::condition_variable& _wake = *new std::condition_variable;
    void (*_job)(void* arg, int part);
    void* _jobArg;
    bool _started, _go, _done;
    // (GCC's word: patch_engine.py takes the standard one out of every file.)
    __thread int _self;

    void Helper()
    {
        _self = 1;
        std::unique_lock<std::mutex> lock(_mutex);
        for (;;)
        {
            _wake.wait(lock, [] { return _go; });
            _go = false;
            auto job = _job;
            auto arg = _jobArg;
            lock.unlock();
            job(arg, 1);
            lock.lock();
            _done = true;
            _wake.notify_all();
        }
    }
} // namespace

void RctPairRun(void (*work)(void* arg, int part), void* arg)
{
    if (!gRctTwoThreads)
    {
        work(arg, 0);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if (!_started)
        {
            _started = true;
            std::thread(Helper).detach();
        }
        _job = work;
        _jobArg = arg;
        _go = true;
        _done = false;
    }
    _wake.notify_all();
    work(arg, 0);
    std::unique_lock<std::mutex> lock(_mutex);
    _wake.wait(lock, [] { return _done; });
}

int RctPairSelf()
{
    return _self;
}

#endif
