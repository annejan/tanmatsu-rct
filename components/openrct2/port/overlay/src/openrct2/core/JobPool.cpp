// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-only
//
// In place of upstream's core/JobPool.cpp, which starts a thread for every
// processor. On the badge a job runs where it is added: a thread of its own
// would need a stack that the engine cannot name, and the SD card is one
// queue anyway.

#include "JobPool.h"

JobPool::TaskData::TaskData(std::function<void()> workFn, std::function<void()> completionFn)
    : WorkFn(std::move(workFn))
    , CompletionFn(std::move(completionFn))
{
}

JobPool::JobPool(size_t)
{
}

JobPool::~JobPool()
{
}

void JobPool::AddTask(std::function<void()> workFn, std::function<void()> completionFn)
{
    workFn();
    if (completionFn)
        _completed.emplace_back(nullptr, std::move(completionFn));
}

void JobPool::Join(std::function<void()> reportFn)
{
    while (!_completed.empty())
    {
        auto task = std::move(_completed.front());
        _completed.pop_front();
        task.CompletionFn();
        if (reportFn)
            reportFn();
    }
}

size_t JobPool::CountPending()
{
    return 0;
}

void JobPool::ProcessQueue()
{
}
