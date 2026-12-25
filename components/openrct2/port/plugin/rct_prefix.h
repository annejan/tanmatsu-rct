// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// In front of every C++ file of the engine (-include).
#pragma once
#ifdef __cplusplus
// errno is a thread-local variable of the app's tasks, and the plugin has no
// thread-local storage of its own: it asks the app. This must stand before
// the C++ library's headers, whose inline functions (std::stoi) read errno.
#    include <errno.h>
extern "C" int* rct_host_errno(void);
#    undef errno
#    define errno (*rct_host_errno())

extern "C" void rct_host_log(const char* line);

// Headers that the compilers of 2021 included by themselves.
#    include <algorithm>
#    include <cerrno>
#    include <climits>
#    include <cstdint>
#    include <cstdio>
#    include <cstring>
#    include <limits>
#    include <optional>
#    include <stdexcept>
#    include <string>

// The C library writes these as "long": `auto x = INT32_MIN` must be an int.
#    undef INT32_MIN
#    undef INT32_MAX
#    undef UINT32_MAX
#    define INT32_MIN (-2147483647 - 1)
#    define INT32_MAX 2147483647
#    define UINT32_MAX 4294967295U
#endif
