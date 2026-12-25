// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// See utypes.h. The converter writes Windows-1252 or UTF-8.
#pragma once

#include "unistr.h"

struct UConverter
{
    bool utf8;
};
UConverter* ucnv_open(const char* codepage, UErrorCode* status);
void ucnv_close(UConverter* conv);
int8_t ucnv_getMaxCharSize(const UConverter* conv);
// source is what UnicodeString::getTerminatedBuffer() gave: the string itself.
void ucnv_fromUnicode(
    UConverter* conv, char** target, const char* targetLimit, const UChar** source, const UChar* sourceLimit, int32_t* offsets,
    bool flush, UErrorCode* status);
