// r4t.h                                       Copyright 2026 Arthur Norman

/**************************************************************************
 * Copyright (C) 2026, Arthur Norman                                      *
 *                                                                        *
 * Redistribution and use in source and binary forms, with or without     *
 * modification, are permitted provided that the following conditions are *
 * met:                                                                   *
 *                                                                        *
 *     * Redistributions of source code must retain the relevant          *
 *       copyright notice, this list of conditions and the following      *
 *       disclaimer.                                                      *
 *     * Redistributions in binary form must reproduce the above          *
 *       copyright notice, this list of conditions and the following      *
 *       disclaimer in the documentation and/or other materials provided  *
 *       with the distribution.                                           *
 *                                                                        *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS    *
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT      *
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS      *
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE         *
 * COPYRIGHT OWNERS OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,   *
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,   *
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS  *
 * OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND *
 * ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR  *
 * TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF     *
 * THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH   *
 * DAMAGE.                                                                *
 *************************************************************************/

// $Id: d5097a39735e771ba5fbe345cb446886534b27ec $

#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 1
#endif // _XOPEN_SOURCE

#include <string>
#include <vector>
#include <unordered_set>
#include <unordered_map>
#include <map>
#include <filesystem>
#include <locale>
#include <codecvt>
#include <fstream>
#include <iostream>
#include <format>
#include <cstdlib>
#include <cstdio>    
#include <cctype>
#include <cuchar>
#include <cwctype>
#include <cstdlib>
#include <cwchar>              // wcwidth() detects wide chars.
#include <cassert>
#include <unistd.h>

#include "cuckoo.h"

using std::uint32_t;

#ifdef DEBUG
// This is a function to get around initialisation order issues for
// static data.

inline FILE* logfile()
{   static FILE* ff = std::fopen("log.log", "w");
    return ff;
}

#define logprint(...) \
    do { fprintf(logfile(), __VA_ARGS__); fflush(logfile()); } while (false)

#else // DEBUG

#define logprint(...)

#endif // DEBUG

using glyphMap = std::unordered_map<std::string, uint32_t>;
using cplxMap = std::unordered_map<uint32_t, cchar_t>;


extern glyphMap user_names;
extern std::multimap<uint32_t, const char*> user_decode;

inline cplxMap ccharmap;

inline uint32_t name_to_code(const char* name)
{   uint32_t n = codepoints.lookup(name);
    if (n == -1U) return n;
    n &= 0x7fffffff;
    int extra = 0;
    switch (n & 0x0f000000)
    {
    default:
        return n;
    case macron_below:
        extra = 0x0331;
        break;
    case double_low_line:
        extra = 0x0333;
        break;
    case long_solidus:
        extra = 0x0338;
        break;
    case long_vertical_bar:
        extra = 0x20d2;
        break;
    case reverse_solidus:
        extra = 0x20e5;
        break;
    case variation:
        extra = 0xfe00;
        break;
    }
    cchar_t cc;
    std::memset(&cc, 0, sizeof(cc));
    cc.chars[0] = n & 0xffff;
    cc.chars[1] = extra;
    cc.ext_color = fg_white;
    cc.attr = 0;
    return lookup_composite(cc);    
}

extern uint32_t lookup_user_name(string s);
extern uint32_t lookup_name(string s);

// This derives a 32-bit code from a sequence of utf8 encoded characters.
// If the input is malformed it returns -1 and it could then be out of step
// for further bytes.

inline constexpr uint32_t utf8_getc(const char*& b)
{   int c = *b++ & 0xff, c1;
    if (c < 0x80) return c;       // Basic Latin block
    else if (c < 0xc0) return -1; // illegal continuation byte
    else if (c < 0xe0)            // 2 bytes
    {   c1 = *b++;
        if ((c1 & 0xc0) != 0x80) return -1; // continuation byte needed.
        c = (c & 0x1f)<<6 | (c1 & 0x3f);
        if (c < 0x80) return -1;  // redundant representation
        else return c;
    }
    else if (c < 0xf0)            // 3 bytes
    {   c1 = *b++;
        if ((c1 & 0xc0) != 0x80) return -1; // continuation byte needed.
        c = (c & 0x1f)<<6 | (c1 & 0x3f);
        c1 = *b++;
        if ((c1 & 0xc0) != 0x80) return -1; // continuation byte needed.
        c = c<<6 | (c1 & 0x3f);
        if (c < 0x7ff) return -1;  // redundant representation
        if (c >= 0xd000 && c <= 0xdfff) return -1;
                                   // surrogate pairs not allowed here.
        else return c;
    }
    else if (c < 0xf8)            // 4 bytes
    {   c1 = *b++;
        if ((c1 & 0xc0) != 0x80) return -1; // continuation byte needed.
        c = (c & 0x1f)<<6 | (c1 & 0x3f);
        c1 = *b++;
        if ((c1 & 0xc0) != 0x80) return -1; // continuation byte needed.
        c = c<<6 | (c1 & 0x3f);
        c1 = *b++;
        if ((c1 & 0xc0) != 0x80) return -1; // continuation byte needed.
        c = c<<6 | (c1 & 0x3f);
        if (c < 0xffff) return -1;  // redundant representation
        if (c > 0x10ffff) return -1;
        else return c;
    }
    else return  -1;                // illegal utf8 for extra big code.
}

// Report on whether a codepoint is one that modifies the previous
// characters rather than being a regular spacing characters of itself.

inline constexpr bool is_combining(int32_t ch)
{   uint32_t w = codepoints.lookup(ch);
    if (w == -1U || (w & 0x80000000) == 0) return false;
    return true;
}

// end of r4t.h
