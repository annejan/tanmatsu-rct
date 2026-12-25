// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// In place of ICU (30 MB of tables) for core/String.cpp: UTF-8, UTF-32 and
// Windows-1252, which is what RollerCoaster Tycoon 2's files in a western
// language hold. Other code pages are read as Windows-1252.
#pragma once

#include <cstdint>
#include <string>

#define U_SIZEOF_WCHAR_T 4
using UChar = char16_t;
using UChar32 = int32_t;
enum UErrorCode
{
    U_ZERO_ERROR = 0,
    U_UNSUPPORTED = 1,
};
#define U_FAILURE(x) ((x) > U_ZERO_ERROR)
inline const char* u_errorName(UErrorCode)
{
    return "not supported on the badge";
}
