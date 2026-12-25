// r4t.cpp                                        Copyright A C Norman 2026

/**************************************************************************
 * Copyright (C) 2026, Codemist.                         A C Norman       *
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

// This program acts as a layer between the terminal you are running
// from (eg xterm or whatever) and an application. Typical "applications"
// might be "bash" or "vi".
// When this program in run in a windows of size W*H it provides a W*(H-1)
// region for use by the application it runs. That leaves one line for
// informatory messages.
// Key-presses are passed down to the hosted application save that use
// of the 12 function keys are intercepted. Based on the most recent few
// key-strokes a character or sequence of characters will be predicted
// and F1 to F12 can select between predictions. So supose "...bet" has
// been typed, then there are several replacements that will be offered:
// &beta;, &beth;, be&eta;, b&eth;, b&eta;, &top;, &tau; and various
// others. The bottom line of the screen should display as many of the
// choices as will fit indicating which function key each will be activated
// by. When the function key is pressed the start of the word will be
// replaced by the character it names. Especially for user-provided names
// a word can expand into a sequence of characters (and one special case
// for that will be when some are combining diacriticals). But e.g. by
// declaring that "http" stands for "http://" in the user configuration
// file ($HOME/.unicode) that expansion could be offered after just the
// first one or two of its letters were entered.
// The "$HOME/.uncode file used "#" to introduce comments, but basically
// consists of a sequence of line
//      name c1 c2 ,,,
// where "name" is the name of a shortcut and must be spelt using just
// basic latin plane alphanumeric characters and underscores. The entries
// c1, c2 etc can either be codepoints expressed in hexadecimal or
// character sequences enclosed in doublequotes (and with "\" an escape
// character within. In the file the contents of such strings are provided
// as utf-8 sequences, and that will be what eventually gets passed down
// to the application.
//
// A special case is if "name" is one of the strings "F1" to "F12",
// "shiftF1" to "shiftF12", "ctrlF1" to "ctrlF12" or "shiftctrlF1"
// to "shiftctrlF12" and following that usage pressing the named
// key generates the specified replacement without considering context,
// and sortcuts based on completion will never be bound to that key.


// $Id$

#if 0
#include <iostream>
#include <fstream>
#include <cwchar>
#include <iomanip>
#include <string>
#include <vector>
#include <algorithm>
#include <termios.h>
#include <unistd.h>
#include <pty.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>
#endif

#include "r4t.h"

#ifdef DEBUG

FILE* logfile = std::fopen("log.log", "w");

void logprintf(const char* format, ...)
{   va_list args;
    va_start(args, format);
    std::vfprintf(logfile, format, args);
    va_end(args); 
}

#else

void logprintf(const char* format, ...)
{
}

#endif // DEBUG

// The following will return 2 for characters that take up two spaces
// on the line:
// int wcwidth(uint32_t codepoint): width of display for character.


#if 0
// Derives a 32-bit code from a sequence of utf8 encoded characters.
// If the input is malformed it returns -1 and it could then be out of step
// for further bytes.

inline constexpr uint32_t utf8_getc(const char*& b)
{   int c = *b++ & 0xff, c1;
    if (c < 0x80) return c;       // Basic Latin block
    else if (c < 0xc0) return -1; // illegal continuation byte
    else if (c < 0xe0)            // 2 bytes
    {   c1 = *b++ & 0xff;
        if ((c1 & 0xc0) != 0x80) return -1; // continuation byte needed.
        c = (c & 0x1f)<<6 | (c1 & 0x3f);
        if (c < 0x80) return -1;  // redundant representation
        else return c;
    }
    else if (c < 0xf0)            // 3 bytes
    {   c1 = *b++ & 0xff;
        if ((c1 & 0xc0) != 0x80) return -1; // continuation byte needed.
        c = (c & 0x1f)<<6 | (c1 & 0x3f);
        c1 = *b++ & 0xff;
        if ((c1 & 0xc0) != 0x80) return -1; // continuation byte needed.
        c = c<<6 | (c1 & 0x3f);
        if (c < 0x7ff) return -1;  // redundant representation
        if (c >= 0xd000 && c <= 0xdfff) return -1;
                                   // surrogate pairs not allowed here.
        else return c;
    }
    else if (c < 0xf8)            // 4 bytes
    {   c1 = *b++ & 0xff;
        if ((c1 & 0xc0) != 0x80) return -1; // continuation byte needed.
        c = (c & 0x1f)<<6 | (c1 & 0x3f);
        c1 = *b++ & 0xff;
        if ((c1 & 0xc0) != 0x80) return -1; // continuation byte needed.
        c = c<<6 | (c1 & 0x3f);
        c1 = *b++ & 0xff;
        if ((c1 & 0xc0) != 0x80) return -1; // continuation byte needed.
        c = c<<6 | (c1 & 0x3f);
        if (c < 0xffff) return -1;  // redundant representation
        if (c > 0x10ffff) return -1;
        else return c;
    }
    else return  -1;                // illegal utf8 for extra big code.
}
#endif

// Writes some bytes to the char array

void to_utf8(uint32_t ch, char*& p)
{   if (ch <= 0x7f) *p++ = ch;
    else if (ch <= 0x7ff)
    {   *p++ = 0xc0 | ((ch >> 6) & 0x1f);
        *p++ = 0x80 | ch;
    }
    else if (ch <= 0x7ff)
    {   *p++ = 0xc0 | (ch >> 6);
        *p++ = 0x80 | (ch & 0x3f);
    }
    else if (ch <= 0xffff)
    {   *p++ = 0xe0 | (ch >> 12);
        *p++ = 0x80 | ((ch >> 6) & 0x1f);
        *p++ = 0x80 | (ch & 0x3f);
    }
    else if (ch <= 0x10ffff)
    {   *p++ = 0xf0 | (ch >> 18);
        *p++ = 0x80 | ((ch >> 12) & 0x1f);
        *p++ = 0x80 | ((ch >> 6) & 0x1f);
        *p++ = 0x80 | (ch & 0x3f);
    }
    else *p++ = '?'; // Not in Unicode range
}

// --- SHADOW LINE TRACKER ---

class ShadowLine
{
public:
    std::string buffer;
    size_t cursor = 0;

    void insert(const std::string& s)
    {   buffer.insert(cursor, s);
        cursor += s.length();
    }

    void erase(size_t len)
    {   if (len == 0 || cursor == 0) return;
        size_t actual = std::min(len, cursor);
        buffer.erase(cursor - actual, actual);
        cursor -= actual;
    }

    void move_cursor(int delta)
    {   int new_pos = static_cast<int>(cursor) + delta;
        if (new_pos >= 0 && new_pos <= static_cast<int>(buffer.length()))
        {   cursor = static_cast<size_t>(new_pos);
        }
    }

    void clear()
    {   buffer.clear();
        cursor = 0;
    }

    std::string get_text() const
    {   return buffer;
    }
};

// --- TERMINAL PROXY ---

enum intercept
{   NONE = 0,
    LEFT,         RIGHT,
    F0,
    F1,           F2,           F3,           F4,
    F5,           F6,           F7,           F8,
    F9,           F10,          F11,          F12,
    shiftF1,      shiftF2,      shiftF3,      shiftF4,
    shiftF5,      shiftF6,      shiftF7,      shiftF8,
    shiftF9,      shiftF10,     shiftF11,     shiftF12,
    ctrlF1,       ctrlF2,       ctrlF3,       ctrlF4,
    ctrlF5,       ctrlF6,       ctrlF7,       ctrlF8,
    ctrlF9,       ctrlF10,      ctrlF11,      ctrlF12,
    shiftctrlF1,  shiftctrlF2,  shiftctrlF3,  shiftctrlF4,
    shiftctrlF5,  shiftctrlF6,  shiftctrlF7,  shiftctrlF8,
    shiftctrlF9,  shiftctrlF10, shiftctrlF11, shiftctrlF12
};


class TerminalProxy
{
private:
    int pty_fd;
    ShadowLine shadow;
    struct termios orig_termios;

// Helper to detect multi-byte ANSI sequences (Arrows, F-keys)
// Returns true if it's a recognized sequence we want to intercept
// and sets intercepted to identify what was observed.
// Note that the encoding for function keys can very across terminal
// models and is not as tidily sequential as one might have at first
// expected. This crude set of spelt-out tests is good enough for this
// application. If many more were being handled a table-based scheme would
// make sense.

    bool process_escape_sequence(const std::vector<unsigned char>& seq,
                                 intercept& intercepted)
    {   intercepted = NONE;

// Arrow Keys

        if (seq == std::vector<unsigned char> {0x1b, '[', 'D'})
        {   shadow.move_cursor(-1);
            shortcut_line();
            intercepted = LEFT;
            return true;
        }
        if (seq == std::vector<unsigned char> {0x1b, '[', 'C'})
        {   shadow.move_cursor(1);
            shortcut_line();
            intercepted = RIGHT;
            return true;
        }

// Function-Keys: I provide a table showing the escape sequences that
// are generated by F1 to F12, with two versions for F1 to F4 because
// terminal models do not fully agree in those cases.

        struct FKEYS
        {   const char* bytes;
            intercept code;
        } lookup_table[] =
        {   {"\x1bOP",      F1},       {"\x1b[1;2P",   shiftF1}, 
            {"\x1bOQ",      F2},       {"\x1b[1;2Q",   shiftF2},
            {"\x1bOR",      F3},       {"\x1b[1;2R",   shiftF3},
            {"\x1bOS",      F4},       {"\x1b[1;2S",   shiftF4},
            {"\x1b[11~",    F1},       {"\x1b[11;2~",  shiftF1},
            {"\x1b[12~",    F2},       {"\x1b[12;2~",  shiftF2},
            {"\x1b[13~",    F3},       {"\x1b[13;2~",  shiftF3},
            {"\x1b[14~",    F4},       {"\x1b[14;2~",  shiftF4},
            {"\x1b[15~",    F5},       {"\x1b[15;2~",  shiftF5},
            {"\x1b[17~",    F6},       {"\x1b[17;2~",  shiftF6},
            {"\x1b[18~",    F7},       {"\x1b[18;2~",  shiftF7},
            {"\x1b[19~",    F8},       {"\x1b[19;2~",  shiftF8},
            {"\x1b[20~",    F9},       {"\x1b[20;2~",  shiftF9},
            {"\x1b[21~",    F10},      {"\x1b[21;2~",  shiftF10},
            {"\x1b[23~",    F11},      {"\x1b[23;2~",  shiftF11},
            {"\x1b[24~",    F12},      {"\x1b[24;2~",  shiftF12},  
            {"\x1b[1;5P",   ctrlF1},   {"\x1b[1;6P",   shiftctrlF1}, 
            {"\x1b[1;5Q",   ctrlF2},   {"\x1b[1;6Q",   shiftctrlF2},
            {"\x1b[1;5R",   ctrlF3},   {"\x1b[1;6R",   shiftctrlF3},
            {"\x1b[1;5S",   ctrlF4},   {"\x1b[1;6S",   shiftctrlF4},
            {"\x1b[11;5~",  ctrlF1},   {"\x1b[11:6~",  shiftctrlF1},
            {"\x1b[12;5~",  ctrlF2},   {"\x1b[12:6~",  shiftctrlF2},
            {"\x1b[13;5~",  ctrlF3},   {"\x1b[13:6~",  shiftctrlF3},
            {"\x1b[14;5~",  ctrlF4},   {"\x1b[14:6~",  shiftctrlF4},
            {"\x1b[15;5~",  ctrlF5},   {"\x1b[15:6~",  shiftctrlF5},
            {"\x1b[17;5~",  ctrlF6},   {"\x1b[17:6~",  shiftctrlF6},
            {"\x1b[18;5~",  ctrlF7},   {"\x1b[18:6~",  shiftctrlF7},
            {"\x1b[19;5~",  ctrlF8},   {"\x1b[19:6~",  shiftctrlF8},
            {"\x1b[20;5~",  ctrlF9},   {"\x1b[20:6~",  shiftctrlF9},
            {"\x1b[21;5~",  ctrlF10},  {"\x1b[21:6~",  shiftctrlF10},
            {"\x1b[23;5~",  ctrlF11},  {"\x1b[23:6~",  shiftctrlF11},
            {"\x1b[24;5~",  ctrlF12},  {"\x1b[24:6~",  shiftctrlF12}
        };

        for (auto w : lookup_table)
        {   const char *s = w.bytes;
            bool found = true;
            for (auto c : seq)
            {   if (c != *s++ & 0xff)
                {   found = false;
                    break;
                }
            }
            if (*s != 0) found = false;
            if (found)
            {   intercepted = w.code;
                return true;
            }
        }

        return false;
    }

    void xwrite(int file, const void* data, size_t len)
    {   int r = write(file, data, len);
    }

// These tables hold the current interpretation of each function key.
// When Fn is pressed I will want to transmit delkey[n] deletes followed
// by everything in the string funkey[n].

    int delkey[4*12+1] =
    {   0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    };

    std::string funkey[4*12+1] =
    {   "unused",

        "\xce\xb1", "\xce\xb2", "\xce\xb3", "\xce\xb4",
        "\xce\xb5", "\xce\xb6", "\xce\xb7", "\xce\xb8",
        "\xce\xb9", "\xce\xba", "\xce\xbb", "\xce\xbc",

        "\xce\x91", "\xce\x92", "\xce\x93", "\xce\x94",
        "\xce\x95", "\xce\x96", "\xce\x97", "\xce\x98",
        "\xce\x99", "\xce\x9a", "\xce\x9b", "\xce\x9c",

        "\xce\xb1", "\xce\xb2", "\xce\xb3", "\xce\xb4",
        "\xce\xb5", "\xce\xb6", "\xce\xb7", "\xce\xb8",
        "\xce\xb9", "\xce\xba", "\xce\xbb", "\xce\xbc",

        "\xce\x91", "\xce\x92", "\xce\x93", "\xce\x94",
        "\xce\x95", "\xce\x96", "\xce\x97", "\xce\x98",
        "\xce\x99", "\xce\x9a", "\xce\x9b", "\xce\x9c"
    };

#if 1

    bool comes_before(std::string u, const char* v, size_t n)
    {   for (int i=0; i<n; i++)
            if (u[i] != v[i]) return u[i] < v[i];
        return false;
    }

    bool comes_before(const char* u, std::string v, size_t n)
    {   for (int i=0; i<n; i++)
            if (u[i] != v[i]) return u[i] < v[i];
        return false;
    }

// Given a string check whether it denotes a textual
// representation of some Unicode character. I have some lists of
// character names and also allow 4 or 6-gigit hex values where
// digits beyond '9' must be given in lower case, i.e. a-f not A-F.

// I have lookup_user_name as a separate function because I want to
// do a complete search there before considering other options.

    uint32_t lookup_user_name(std::string s1)
    {
#if 0
User-provided names are not yet implemented. And thet will want to map
names onto more or less arbitrary utf-8 sequences rather than the codepoints
shown here.
        if (user_names.count(s1) != 0)
        {   uint32_t ch = user_names[s1];
// If the name I find is just the character itself I will reject the match.
// This arises because there can be entries like "A = 0x41" in the tables.
            if (s1.length() == 1 && ch == s1[0]) return -1U;
            else return ch;
        }
#endif
        return -1U;
    }

    bool ishexnum(std::string s)
    {   if (s.length() != 4 && s.length() != 6) return false;
        for (auto ch : s)
        {   if (!(('0' <= ch && ch <= '9') ||
                  ('a' <= ch && ch <= 'f'))) return false;
        }
        return true;
    }

    uint32_t lookup_name(std::string s1)
    {   uint32_t val = name_to_code(s1.c_str());
        if (val != -1U)
        {   if (s1.length() != 1 || val != s1[0]) return val;
        }
        if (ishexnum(s1))
        {   int32_t val = std::stoi(s1, nullptr, 16);
// I will disallow numbers that are either too large or that are in the
// range of surrogates.
            if (val > 0x0010ffff ||
                (val >= 0xf800 && val <= 0xdfff)) return -1U;
            return val;
        }
        return -1U;
    }

    std::string r4string(uint32_t ch)
    {   char buff[16];
        char* p = buff;
        to_utf8(ch & 0x00ffffff, p);
        *p = 0;
        return std::string(buff);
    }

// Here shadow.buffer is a string of made up of the most recent
// keystrokes with shadow.cursor indication a point within it.
// Based on that propose some good things to do with the function keys.

    void shortcut_line()
    {   for (int i=1; i<=4*12; i++)
        {   funkey[i] = "";
            delkey[i] = 0;
        }
        int counter = 0;
        std::string line = shadow.buffer;
        int x = shadow.cursor;
// I will search for amy words present in the shadow buffer ending at the
// shadow cursor...
        int i = 0;
        std::string context = line.substr(i, x-i);
// That has found the characters leading up to where the cursor is.
// First see if there are any known character names immediately leading
// up to the cursor.
        std::string w = context;
        logprintf("context for shortcut = %s\n", w.c_str());
        uint32_t ch = 0;
        while (w.length() != 0)
        {   ch = lookup_user_name(w);
            if (ch != -1U && counter < 10/*12*/)   // Found an exact match
            {   counter++;
                funkey[counter] = r4string(ch);
                delkey[counter] = w.length();
            }
            w.erase(0, 1);
        }
        w = context;
        while (w.length() != 0)
        {   logprintf("name for shortcut = %s\n", w.c_str());
            ch = lookup_name(w);
            if (ch != -1U && counter < 10/*12*/)   // Found an exact match
            {   counter++;
                logprintf("Key %d bound to %d length %d\n",
                          counter, (int)ch, (int)w.length());
                funkey[counter] = r4string(ch);
                delkey[counter] = w.length();
            }
            w.erase(0, 1);
        }
// I have now handled all the cases where a sequence of characters ahead
// of the cursor are a full version of the name of a character. Now I will
// look for cases where what we have is the prefix of a name. Here there
// are two variable in play - how close to having completed a word I
// and and how long that word is.
        i = x - 8;
        if (i < 0) i = 0;
        context = line.substr(i, x-i);
// Now context is the (up to) 8 characters before the cursor.
        size_t len;
        while ((len = context.length()) != 0 && counter < 10/*12*/)
        {   for (size_t len1=len+1; len1<10 && counter<10/*12*/; len1++)
            {   int start = codepoints.namelenp[len1];
                int end   = codepoints.namelenp[len1+1]-1;
// Now the names at codepoints.alphanames[j] for i on [start,end] are all
// the ones with a length len1 - ie they can need another one or more
// characters to become complete. They are listed in alphabetic order.
// I want to trim down to just the ones (if any!) matching context. For
// a first version I will use a linear scan, but later I can move to using
// a binary chop to go rather faster. But there will be roughly between 200
// and 500 candidates, so the linear search mnay well be good enough.
                while (start <= end &&
                       comes_before(codepoints.alphanames[start], context, len))
                    start++;
                while (start <= end &&
                       comes_before(context, codepoints.alphanames[end], len))
                    end--;
                for (int j=start; j<=end; j++)
                {
    logprintf("prefix=%s length %d match is %s\n",
            context.c_str(), (int)len, codepoints.alphanames[j]);
                    std::string name = codepoints.alphanames[j];
                    ch = lookup_user_name(name);
                    if (ch == -1U) ch = lookup_name(name);
                    if (ch == -1U) continue;
                    uint32_t w = codepoints.lookup(ch);
    logprintf("!!! ch=%.8x   w = %.8x\n", ch, w);
                    if ((w & 0x80000000) != 0)
                    {   // Maybe flag it to be coloured?
                    }
                    if (counter < 10/*12*/)
                    {   counter++;
    logprintf("function key %d => %.8x\n", (int)counter, (int)ch);
                        funkey[counter] = r4string(ch);
                        delkey[counter] = context.length();
                    }
                }
            }
            context.erase(0, 1);
        }
    }


#endif

    void render_shortcut()
    {   struct winsize ws;
        ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws);
// ws now has fields:
//   ws_col
//   ws_row
//   ws_xpixel
//   ws_ypixel
// giving the current size of the window. I will use this information to
// write to the bottom row using only the permitted number of columns.
//
// 1. Save current cursor position
// 2. Move to bottom row, column 1
// 3. Clear line, print shortcut
// 4. Restore cursor position
        std::string shortcut;
        int len = 0;
        std::string next_gap = "";
        for (int i=1; i<=10/*12*/; i++)
        {   std::string next = next_gap;
            if (i > 9) next += '1';
            next += '0' + (i%10);
            next += ": ";
// Here I want to count the number of character positions that funkey[i]
// will use when displayed. Three special issues arise:
//  Some unicode characters display using two columns. This includes many
//     CJK ones and many emojis such as &hammer;
//  There are combining characters that do not themselves use space because
//     they work by partially overwriting whatever came before them. Eg these
//     are used for some accents and also sometimes to build up complex marks.
//  If a combining character was the first in funkey[i] I want to prefix
//     it with a space so that it has something to combine with.
            const char* p = funkey[i].c_str();
            int flen = 0;
            uint32_t ch;
            while ((ch = utf8_getc(p)) > 0)
            {   if (is_combining(ch))
                {   if (flen == 0)
                    {   next += ' ';
                        flen = 1;
                    }
                }
                else if (wcwidth(ch) == 2) flen += 2;
                else flen++;
            }
            len = next.length();
            next += funkey[i];
            len += flen;
            if (len >= ws.ws_col) break;
            shortcut += next;
// If funkey[i] is a string that will only use a single column then I will
// use an extra space here - noting that some Unicode characters are of
// width 2 and there can also be combinations of base characters and
// diagriticals - so merely looking at the number of bytes in funkey[i]
// is not really good enough. And of course funkey[i] is rendered in utf-8
            next_gap = flen==1 ? "  " : " ";
        }
        std::string cmd = "\x1b[s"; // Save cursor
        cmd += "\x1b[" + std::to_string(ws.ws_row) + ";1H"; // Move to bottom
        cmd += "\x1b[2K"; // Clear line
        cmd += shortcut;
        cmd += "\x1b[u"; // Restore cursor
        xwrite(STDOUT_FILENO, cmd.data(), cmd.size());
    }

    void process_funkey(int n)
    {   if (funkey[n].length() == 0) return;
        for (int i=0; i<delkey[n]; i++)
            xwrite(pty_fd, "\x08", 1);
        xwrite(pty_fd, funkey[n].c_str(), funkey[n].size());
    }

public:

    void run(char** argv)
    {
// 1. Prepare PTY with one less row
        struct winsize ws;
        ioctl(STDIN_FILENO, TIOCGWINSZ, &ws);
        ws.ws_row -= 1;

        pid_t pid = forkpty(&pty_fd, nullptr, nullptr, &ws);
        if (pid < 0)
        {   perror("forkpty");
            return;
        }

        if (pid == 0)
        {   // Child process
            execvp(argv[0], argv);
            perror("execvp");
            exit(1);
        }

// 2. Set local terminal to Raw Mode to intercept every keystroke
        tcgetattr(STDIN_FILENO, &orig_termios);
        struct termios raw = orig_termios;
        cfmakeraw(&raw);
        tcsetattr(STDIN_FILENO, TCSANOW, &raw);

// 3. Main Loop
        pollfd fds[2];
        fds[0].fd = STDIN_FILENO; fds[0].events = POLLIN;
        fds[1].fd = pty_fd;      fds[1].events = POLLIN;

        while (true)
        {   int status;
            pid_t rval = waitpid(pid, &status, WNOHANG);
            if (rval > 0) break;   // child has terminated
            int ret = poll(fds, 2, -1);
            if (ret <= 0) break;
// --- HANDLE KEYBOARD (Input -> PTY) ---
            if (fds[0].revents & POLLIN)
            {   unsigned char buf[16];
                ssize_t n = read(STDIN_FILENO, buf, sizeof(buf));
                if (n <= 0) break;
// Logic for Escape Sequences (Arrows, F-Keys)
                if (buf[0] == 0x1b && n > 1)
                {   std::vector<unsigned char> seq;
                    for(int i=0; i<n; ++i) seq.push_back(buf[i]);
                    intercept intercepted = NONE;
                    if (process_escape_sequence(seq, intercepted))
                    {
// If it's an F-key, we DON'T send it to PTY, we run our logic
                        switch (intercepted)
                        {
                        case NONE:
                            break;
                        case F1: case F2:  case F3: case F4:
                        case F5: case F6:  case F7: case F8:
                        case F9: case F10: case F11:case F12:
                        case shiftF1:      case shiftF2:
                        case shiftF3:      case shiftF4:
                        case shiftF5:      case shiftF6:
                        case shiftF7:      case shiftF8:
                        case shiftF9:      case shiftF10:
                        case shiftF11:     case shiftF12:
                        case ctrlF1:       case ctrlF2:
                        case ctrlF3:       case ctrlF4:
                        case ctrlF5:       case ctrlF6:
                        case ctrlF7:       case ctrlF8:
                        case ctrlF9:       case ctrlF10:
                        case ctrlF11:      case ctrlF12:
                        case shiftctrlF1:  case shiftctrlF2:
                        case shiftctrlF3:  case shiftctrlF4:
                        case shiftctrlF5:  case shiftctrlF6:
                        case shiftctrlF7:  case shiftctrlF8:
                        case shiftctrlF9:  case shiftctrlF10:
                        case shiftctrlF11: case shiftctrlF12:
                             process_funkey(intercepted - F0);
                            break;


                        case LEFT:
                        case RIGHT:
                            xwrite(pty_fd, (char*)buf, n);
                            break;
                        }
                    }
                    else
                    {
// Unknown escape sequence, pass through and also clear the shadow buffer.
                        shadow.clear();
                        shortcut_line();
                        xwrite(pty_fd, (char*)buf, n);
                    }
                }
// Handle Backspace
                else if (buf[0] == 0x7f || buf[0] == 0x08)
                {   shadow.erase(1);
                    shortcut_line();
                    xwrite(pty_fd, "\x7f", 1);
                }
// Handle Enter
                else if (buf[0] == '\r' || buf[0] == '\n')
                {   shadow.clear();
                    shortcut_line();
                    xwrite(pty_fd, buf, n);
                }
// Handle Normal Characters
                else
                {   shadow.insert(std::string((char*)buf, n));
                    shortcut_line();
                    xwrite(pty_fd, (char*)buf, n);
                }
                render_shortcut();
            }

// --- HANDLE PTY (Output -> Screen) ---
            if (fds[1].revents & POLLIN)
            {   char out_buf[4096];
                ssize_t n = read(pty_fd, out_buf, sizeof(out_buf));
                if (n <= 0) break;
// Simply pass the bytes through to the real terminal
                xwrite(STDOUT_FILENO, out_buf, n);
                render_shortcut();
            }
        }

// Cleanup
        tcsetattr(STDIN_FILENO, TCSANOW, &orig_termios);
    }
};

int main(int argc, char** argv)
{   if (argc < 1)
    {   std::cerr << "Usage: " << argv[0] << " <command> [args...]\n";
        return 1;
    }
    TerminalProxy proxy;
    proxy.run(argv + 1);
// I am liable to have stuff on the bottom row of the screen and I want to
// clear it as I exit.
    struct winsize ws;
    ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws);               // Get window size
    std::string cmd = "\x1b[s";                          // Save cursor
    cmd += "\x1b[" + std::to_string(ws.ws_row) + ";1H";  // Move to bottom
    cmd += "\x1b[2K";                                    // Clear line
    cmd += "\x1b[u";                                     // Restore cursor
    int r = write(STDOUT_FILENO, cmd.data(), cmd.size());
    std::cout << "\n";
    return 0;
}

// end of r4t.cpp
