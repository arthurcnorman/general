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

#include <iostream>
#include <fstream>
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

std::ofstream logg("log.log");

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
    LEFT,
    RIGHT,
    F1,
    F2,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    F11,
    F12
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
            intercepted = LEFT;
            return true;
        }
        if (seq == std::vector<unsigned char> {0x1b, '[', 'C'})
        {   shadow.move_cursor(1);
            intercepted = RIGHT;
            return true;
        }

        // Function-Keys

        if (seq == std::vector<unsigned char> {0x1b, '[', '1', '1', '~'} ||  // F1
            seq == std::vector<unsigned char> {0x1b, 'O', 'P'})
        {   intercepted = F1;
            return true;
        }
        if (seq == std::vector<unsigned char> {0x1b, '[', '1', '2', '~'} ||  // F2
            seq == std::vector<unsigned char> {0x1b, 'O', 'Q'})
        {   intercepted = F2;
            return true;
        }
        if (seq == std::vector<unsigned char> {0x1b, '[', '1', '3', '~'} ||  // F3
            seq == std::vector<unsigned char> {0x1b, 'O', 'R'})
        {   intercepted = F3;
            return true;
        }
        if (seq == std::vector<unsigned char> {0x1b, '[', '1', '4', '~'} ||  // F4
            seq == std::vector<unsigned char> {0x1b, 'O', 'S'})
        {   intercepted = F4;
            return true;
        }
        if (seq == std::vector<unsigned char> {0x1b, '[', '1', '5', '~'})  // F5
        {   intercepted = F5;
            return true;
        }
        if (seq == std::vector<unsigned char> {0x1b, '[', '1', '7', '~'})  // F6
        {   intercepted = F6;
            return true;
        }
        if (seq == std::vector<unsigned char> {0x1b, '[', '1', '8', '~'})  // F7
        {   intercepted = F7;
            return true;
        }
        if (seq == std::vector<unsigned char> {0x1b, '[', '1', '9', '~'})  // F8
        {   intercepted = F8;
            return true;
        }
        if (seq == std::vector<unsigned char> {0x1b, '[', '2', '0', '~'})  // F9
        {   intercepted = F9;
            return true;
        }
        if (seq == std::vector<unsigned char> {0x1b, '[', '2', '1', '~'})  // F10
        {   intercepted = F10;
            return true;
        }
        if (seq == std::vector<unsigned char> {0x1b, '[', '2', '3', '~'})  // F11
        {   intercepted = F11;
            return true;
        }
        if (seq == std::vector<unsigned char> {0x1b, '[', '2', '4', '~'})  // F12
        {   intercepted = F12;
            return true;
        }

        return false;
    }

    void xwrite(int file, const void* data, size_t len)
    {   int r = write(file, data, len);
    }

    void render_status()
    {   struct winsize ws;
        ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws);

        // 1. Save current cursor position
        // 2. Move to bottom row, column 1
        // 3. Clear line, print status
        // 4. Restore cursor position
        std::string status = "[ Shadow: " + shadow.get_text() + " ]";

        std::string cmd = "\x1b[s"; // Save cursor
        cmd += "\x1b[" + std::to_string(ws.ws_row) + ";1H"; // Move to bottom
        cmd += "\x1b[2K"; // Clear line
        cmd += status;
        cmd += "\x1b[u"; // Restore cursor

        xwrite(STDOUT_FILENO, cmd.data(), cmd.size());
    }

public:
    void run(char** argv)
    {   // 1. Prepare PTY with one less row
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
// It is possible that ^Z to suspend the child task would lead to this
// detecting a change of status and hence editing!
            pid_t rval = waitpid(pid, &status, WNOHANG);
            if (rval > 0)
            {   logg << "Child seems to have terminated\n" << std::flush;
                break;
            }
            int ret = poll(fds, 2, -1);
            if (ret <= 0) break;
            // --- HANDLE KEYBOARD (Input -> PTY) ---
            if (fds[0].revents & POLLIN)
            {   unsigned char buf[16];
                ssize_t n = read(STDIN_FILENO, buf, sizeof(buf));
                if (n <= 0) break;
//              for (int i=0; i<n; i++)
//                 logg << std::hex << (int)buf[i] << std::dec
//                      << "(" << buf[i] << ") " << std::flush;


// Logic for Escape Sequences (Arrows, F-Keys)
                if (buf[0] == 0x1b && n > 1)
                {   std::vector<unsigned char> seq;
                    for(int i=0; i<n; ++i) seq.push_back(buf[i]);
//logg << "Try excape sequence\n" << std::flush;
                    intercept intercepted = NONE;
                    if (process_escape_sequence(seq, intercepted))
                    {   // If it's an F-key, we DON'T send it to PTY, we run our logic
                        switch (intercepted)
                        {
                        case F1:
                            if (shadow.get_text().find("bet") != std::string::npos)
                            {   shadow.insert("a");
                                shadow.insert(" ");
                                shadow.insert("Greek_Letter");
                                // Inject the string into the actual shell
                                std::string completion = "\x7f\x7f\x7f\xce\xb2";
                                xwrite(pty_fd, completion.c_str(), completion.size());
                            }
                            break;
                        case LEFT:
                        case RIGHT:
                            xwrite(pty_fd, (char*)buf, n);
                            break;
                        }
                    }
                    else
                    {   // Unknown escape sequence, pass through
                        xwrite(pty_fd, (char*)buf, n);
                    }
                }
                // Handle Backspace
                else if (buf[0] == 0x7f || buf[0] == 0x08)
                {   shadow.erase(1);
                    xwrite(pty_fd, "\x7f", 1);
                }
                // Handle Enter
                else if (buf[0] == '\r' || buf[0] == '\n')
                {   shadow.clear();
                    xwrite(pty_fd, buf, n);
                }
                // Handle Normal Characters
                else
                {   shadow.insert(std::string((char*)buf, n));
                    xwrite(pty_fd, (char*)buf, n);
                }
                render_status();
            }

            // --- HANDLE PTY (Output -> Screen) ---
            if (fds[1].revents & POLLIN)
            {   char out_buf[4096];
                ssize_t n = read(pty_fd, out_buf, sizeof(out_buf));
                if (n <= 0) break;

                // Simply pass the bytes through to the real terminal
                xwrite(STDOUT_FILENO, out_buf, n);
                render_status();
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
    return 0;
}

// end of r4t.cpp
