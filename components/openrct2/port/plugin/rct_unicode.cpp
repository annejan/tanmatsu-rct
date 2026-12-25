// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The small part of ICU that core/String.cpp uses (unicode/utypes.h).

#include <cstring>
#include <unicode/ucnv.h>

namespace
{
    // Windows-1252, 0x80 to 0x9F; the rest is Latin-1.
    const char16_t high1252[32] = { 0x20AC, 0x81,   0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                                    0x2039, 0x0152, 0x8D,   0x017D, 0x8F,   0x90,   0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                                    0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D,   0x017E, 0x0178 };

    void appendUtf8(std::string& out, char32_t c)
    {
        if (c < 0x80)
            out += static_cast<char>(c);
        else if (c < 0x800)
        {
            out += static_cast<char>(0xC0 | (c >> 6));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
        else if (c < 0x10000)
        {
            out += static_cast<char>(0xE0 | (c >> 12));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
        else
        {
            out += static_cast<char>(0xF0 | (c >> 18));
            out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }

    std::u32string decodeUtf8(const std::string& text)
    {
        std::u32string out;
        const auto* p = reinterpret_cast<const unsigned char*>(text.data());
        const auto* end = p + text.size();
        while (p < end)
        {
            char32_t c = *p++;
            int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
            if (more != 0)
                c &= 0x3F >> more;
            for (; more > 0 && p < end && (*p & 0xC0) == 0x80; more--)
                c = (c << 6) | (*p++ & 0x3F);
            out += c;
        }
        return out;
    }
} // namespace

namespace icu
{
    UnicodeString::UnicodeString(const char* text, const char* codepage)
    {
        if (strcmp(codepage, "utf-8") == 0)
        {
            _text = decodeUtf8(text);
            return;
        }
        for (auto p = reinterpret_cast<const unsigned char*>(text); *p != 0; p++)
            _text += (*p >= 0x80 && *p < 0xA0) ? high1252[*p - 0x80] : *p;
    }

    UnicodeString UnicodeString::fromUTF8(const std::string& text)
    {
        UnicodeString s;
        s._text = decodeUtf8(text);
        return s;
    }

    UnicodeString UnicodeString::fromUTF32(const UChar32* text, int32_t length)
    {
        UnicodeString s;
        s._text.assign(reinterpret_cast<const char32_t*>(text), static_cast<size_t>(length));
        return s;
    }

    std::string& UnicodeString::toUTF8String(std::string& out) const
    {
        for (const char32_t c : _text)
            appendUtf8(out, c);
        return out;
    }

    int32_t UnicodeString::toUTF32(UChar32* out, int32_t capacity, UErrorCode&) const
    {
        const int32_t n = std::min(capacity, length());
        memcpy(out, _text.data(), static_cast<size_t>(n) * sizeof(char32_t));
        return n;
    }

    UnicodeString& UnicodeString::toUpper()
    {
        for (char32_t& c : _text)
        {
            if ((c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7))
                c -= 32;
        }
        return *this;
    }
} // namespace icu

UConverter* ucnv_open(const char* codepage, UErrorCode*)
{
    return new UConverter{ strcmp(codepage, "utf-8") == 0 };
}

void ucnv_close(UConverter* conv)
{
    delete conv;
}

int8_t ucnv_getMaxCharSize(const UConverter* conv)
{
    return conv->utf8 ? 4 : 1;
}

void ucnv_fromUnicode(
    UConverter* conv, char** target, const char* targetLimit, const UChar** source, const UChar*, int32_t*, bool, UErrorCode*)
{
    const auto& text = *reinterpret_cast<const icu::UnicodeString*>(*source);
    std::string out;
    for (int32_t i = 0; i < text.length(); i++)
    {
        const char32_t c = text.points()[i];
        if (conv->utf8)
        {
            appendUtf8(out, c);
            continue;
        }
        char byte = '?';
        if (c < 0x80 || (c >= 0xA0 && c < 0x100))
            byte = static_cast<char>(c);
        for (int k = 0; k < 32; k++)
        {
            if (high1252[k] == c)
                byte = static_cast<char>(0x80 + k);
        }
        out += byte;
    }
    const size_t n = std::min<size_t>(out.size(), static_cast<size_t>(targetLimit - *target));
    memcpy(*target, out.data(), n);
    *target += n;
}
