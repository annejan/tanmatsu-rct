// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-only
//
// In place of upstream's interface/StdInOutConsole.cpp, which reads commands
// from a terminal on a thread of its own. The badge has no terminal: what
// the engine writes to its console goes to the log on the card.

#include "../OpenRCT2.h"
#include "InteractiveConsole.h"

#ifdef RCT_TANMATSU
extern "C" void rct_host_log(const char* line);
#else
#    include <cstdio>
static void rct_host_log(const char* line)
{
    std::printf("%s\n", line);
}
#endif

void StdInOutConsole::Start()
{
}

std::future<void> StdInOutConsole::Eval(const std::string& s)
{
    std::promise<void> barrier;
    auto future = barrier.get_future();
    _evalQueue.emplace(std::move(barrier), s);
    return future;
}

void StdInOutConsole::ProcessEvalQueue()
{
    while (_evalQueue.size() > 0)
    {
        auto item = std::move(_evalQueue.front());
        _evalQueue.pop();
        auto promise = std::move(std::get<0>(item));
        auto command = std::move(std::get<1>(item));
        Execute(command);
        promise.set_value();
    }
}

void StdInOutConsole::Clear()
{
}

void StdInOutConsole::Close()
{
    openrct2_finish();
}

void StdInOutConsole::WriteLine(const std::string& s, FormatToken)
{
    rct_host_log(s.c_str());
}
