// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// See utypes.h.
#pragma once

#include "utypes.h"

namespace icu
{
    class UnicodeString
    {
    public:
        UnicodeString() = default;
        UnicodeString(const char* text, const char* codepage);
        static UnicodeString fromUTF8(const std::string& text);
        static UnicodeString fromUTF32(const UChar32* text, int32_t length);
        std::string& toUTF8String(std::string& out) const;
        int32_t toUTF32(UChar32* out, int32_t capacity, UErrorCode& status) const;
        int32_t length() const
        {
            return static_cast<int32_t>(_text.size());
        }
        UnicodeString& toUpper();
        // Code points, not UTF-16: only ucnv_fromUnicode() below reads them.
        const char32_t* points() const
        {
            return _text.c_str();
        }
        const char16_t* getTerminatedBuffer() const
        {
            return reinterpret_cast<const char16_t*>(this);
        }

    private:
        std::u32string _text;
    };
} // namespace icu
