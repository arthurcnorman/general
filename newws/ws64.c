/*
 * Source file for WORCESTAR text editor.
 * Author W. R. Stoye   Copyright (c) January 1983, all rights reserved.
 * Do not alter without the author's explicit permission.
 *
 * Well, in September 2007 W R Stoye authorised release of this code
 * under the Modified BSD License, so the "do not alter" comment no
 * longer applies!
 *
 * V2.0, May 1983 - includes fold and unfold operations
 *
 * V2.1, September 2007 (!). Hacked to use ncurses and run under cygwin
 *                           and 32-bit Linux using a hacked BCPL library.
 *                           Simplify away various optimisations!
 * Further September 2007.   Converted from BCPL to C using the A J Pickard
 *                           conversion tool, and gradually edited with the
 *                           long term goal of becoming readable again.
 * May 2013.                 Attempts to make the code such that it can be
 *                           compiled on a 64-bit system as well as a 32-bit
 *                           one. This involves making more of it into
 *                           slightly more idiomatic C.
 * May 2019.                 Another round of updates!
 * April 2024.               keep a longer trail of backup files.
 *                           A C Norman.
 */

/*
 * This is the output from a BCPL to C converter, but it has then been
 * hand-edited. Quite a lot. In particular this version no longer uses
 * a "global vector".
 */

// #define DEBUG 1

#define _GNU_SOURCE 1  /* wcwidth, wide ncursesw functions */


/* The BCPL to C conversion package used here is by A. J. Pickard 1998  */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <time.h>
#include <signal.h>
#include <stdarg.h>

#include <unistd.h>
#include <sys/stat.h>

void checkresult(int n, int limit, int line)
{   if (n>=0 && n<limit) return;
    printf("Truncated snprintf %d shoudl be less than %d at line %d\n",
		    n, limit, line);
    abort();
}

#if defined WIN32 && defined __AARCH64EL__
// Under msys64 on Windows-for-ARM the support for symolic links is
// "a bit odd" and the functions such as readlink used here on other
// platforms are not available.

#define NO_LINKS 1
#pragma message "msys64 support activated"
#endif

#if !defined NO_LINKS

FILE* ACNfopen(const char* name, const char* mode)
{   struct stat w;
    if (lstat(name, &w) != 0) return fopen(name, mode);
    if (!S_ISLNK(w.st_mode)) return fopen(name, mode);
    char linkname[1000];
    memset(linkname, 0, sizeof(linkname)); // readlink does not append nul.
    checkresult(readlink(name, linkname, sizeof(linkname)), 1000, __LINE__);
    return fopen(linkname, mode);    
}

void ACNremove(const char* name)
{   struct stat w;
    if (lstat(name, &w) != 0) return;
    if (!S_ISLNK(w.st_mode))
    {   remove(name);
        return;
    }
    char linkname[1000];
    memset(linkname, 0, sizeof(linkname)); // readlink does not append nul.
    checkresult(readlink(name, linkname, sizeof(linkname)), 1000, __LINE__);
    remove(linkname);    
}

int ACNrename(const char* name, const char* dest)
{   char linkname[1000], linkdest[1000];
    memset(linkname, 0, sizeof(linkname)); // readlink does not append nul.
    memset(linkdest, 0, sizeof(linkdest)); // readlink does not append nul.
    struct stat w;
    if (lstat(name, &w) != 0) strcpy(linkname, name);
    else if (!S_ISLNK(w.st_mode)) strcpy(linkname, name);
    else checkresult(readlink(name, linkname, sizeof(linkname)), 1000, __LINE__);
    if (lstat(dest, &w) != 0) strcpy(linkdest, dest);
    else if (!S_ISLNK(w.st_mode)) strcpy(linkdest, dest);
    else checkresult(readlink(dest, linkdest, sizeof(linkdest)), 1000, __LINE__);
    return rename(linkname, linkdest);    
}

#else // NO_LINKS

FILE* ACNfopen(const char* name, const char* mode)
{   return fopen(name, mode);
}

void ACNremove(const char* name)
{   remove(name);
}

int ACNrename(const char* name, const char* dest)
{   return rename(name, dest);    
}

#endif // NO_LINKS

/*
 * Parts of the following are extracts from a file of code "termed.c"
 * that I had iplemented for other purposes. It provides support for soem of
 * the LOW LEVEL parts of "curses" behaviour either in a Unix-like world
 * actually using curses/ncurses or in a Windows world using the Windows
 * console API
 */


#ifdef __WIN32

#include <windows.h>
CONSOLE_SCREEN_BUFFER_INFO csb;
int have_windows_console = 0;

void refresh()
{
}

#else /* __WIN32 */

/*
 * I intend to require that any non-Windows system has curses installed
 * for me...
 */

#include <ncursesw/ncurses.h>
#include <locale.h>
#include <wchar.h>

#endif /* __WIN32 */

#include <unistd.h>

int xmax = 0;
int ymax = 0;

#ifndef DEBUG
#define LOG(...)
#else

static FILE *log_file = NULL;

static void write_log(char *s, ...)
{
    va_list x;
    if (log_file == NULL) log_file = ACNfopen("log.log", "w");
    va_start(x, s);
    vfprintf(log_file, s, x);
    va_end(x);
    fflush(log_file);
}

/* Use this as LOG("format string %x ...", args, args); */

#define LOG(...) write_log(__VA_ARGS__)

#endif

static int term_enabled;

#ifdef __WIN32
static HANDLE stdin_handle, stdout_handle;
static WORD plainAttributes, revAttributes;
static DWORD stdin_attributes, stdout_attributes;
#endif

static void term_putchar(int c)
{
#ifdef __WIN32
  if (have_windows_console)
  { DWORD nbytes;
    char buffer[1];
    buffer[0] = c;
    WriteFile(stdout_handle, buffer, 1, &nbytes, NULL);
  }
  else putchar(c);
#else
  LOG("addchar %x\n", c);
  if ((uint32_t)c != 0xFFFFFFFFu)  /* SCREEN_CONT */
  {   cchar_t cc; attr_t a; wchar_t wc[2];
      wc[0] = (wchar_t)c; wc[1] = 0;
      attr_get(&a, NULL, NULL);
      if (setcchar(&cc, wc, a, 0, NULL) == OK) add_wch(&cc);
  }
  refresh();
#endif
}

/*
 * If possible I would like to be able to retrieve the actual size of
 * the current screen, rather than relying on shell variables, like COLUMNS,
 * that could possibly get out of step with reality.
 */

static void measure_screen(void)
{
/*
 * I try to measure the size of the current window or terminal.
 */
#ifdef __WIN32
/*
 * On windows I will expect that the window size has not changed since
 * I read its attributes when starting up.
 */
  if (have_windows_console)
  { xmax = csb.srWindow.Right - csb.srWindow.Left;
    ymax = csb.srWindow.Bottom - csb.srWindow.Top;
  }
  else
  { xmax=79;
    ymax=23; // pretty arbitrary at this stage
  } 
#else
/*
 * Note that the values needed in the BCPL-based code are the
 * index of the last column counting from zero (eg typically 79), while
 * curses hands back a count of columns, (eg 80).
 */
    getmaxyx(stdscr, ymax, xmax);
    xmax--;
    ymax--;
#endif /* __WIN32 */
    LOG("[screen: %dx%d]\n", xmax, ymax);
}

#ifdef __WIN32

COORD topleft = {0, 0};

char save_char[65536];
WORD save_attribute[65536/sizeof(WORD)];
DWORD save_char_count, save_attribute_count;

#else

static int curses_activated = 0;

static void close_curses()
{
    if (term_enabled) endwin();
}

#endif

int colour_terminal = 0;

int term_setup()
{
#ifdef __WIN32
    DWORD w;
    term_enabled = 1;
    have_windows_console = 0;
    colour_terminal = 0;
/*
 * Standard input must be from a character device and must be accepted
 * by the GetConsoleMode function. Well actually I will allow myself to try
 * to continue almost regardless!
 */
    stdin_handle = GetStdHandle(STD_INPUT_HANDLE);
    if (GetFileType(stdin_handle) != FILE_TYPE_CHAR) return 0;
    if (!GetConsoleMode(stdin_handle, &w)) return 0;
/*
 * Standard output must be a character device and a ConsoleScreenBuffer
 */
    stdout_handle = GetStdHandle(STD_OUTPUT_HANDLE);
    if (GetFileType(stdout_handle) != FILE_TYPE_CHAR) return 0;
    if (!GetConsoleScreenBufferInfo(stdout_handle, &csb) ||
        !GetConsoleMode(stdin_handle, &stdin_attributes) ||
        !GetConsoleMode(stdout_handle, &stdout_attributes)) return 0;
    have_windows_console = 1;
    measure_screen();
/*
 * Now I will record the current state of the console output so I can
 * restore it on exit.
 */
    ReadConsoleOutputCharacter(stdout_handle,
                               (LPTSTR)save_char, (xmax+1)*(ymax+1),
                               topleft, &save_char_count);
    ReadConsoleOutputAttribute(stdout_handle,
                               save_attribute, (xmax+1)*(ymax+1),
                               topleft, &save_attribute_count);
    plainAttributes = csb.wAttributes;
    revAttributes = plainAttributes ^
      (FOREGROUND_RED | BACKGROUND_RED |
       FOREGROUND_GREEN | BACKGROUND_GREEN |
       FOREGROUND_BLUE | BACKGROUND_BLUE |
       FOREGROUND_INTENSITY | BACKGROUND_INTENSITY);
    if (!SetConsoleMode(stdout_handle, 0)) return 1;
    if (!SetConsoleMode(stdin_handle,
        ENABLE_WINDOW_INPUT | ENABLE_MOUSE_INPUT)) return 1;
    SetConsoleMode(stdout_handle, stdout_attributes);
    colour_terminal = 1;
#else /* __WIN32 */
    setlocale(LC_ALL, "");   /* ncursesw needs a UTF-8 locale for wide chars */
    initscr();
    start_color();
    cbreak();
    noecho();
    nonl();
    intrflush(stdscr, FALSE);
    keypad(stdscr, TRUE);
    raw();
    nodelay(stdscr, TRUE);
    scrollok(stdscr, TRUE);
    colour_terminal = 0;
LOG("colours available\n");
    init_pair(1, COLOR_BLACK, COLOR_WHITE);
    init_pair(2, COLOR_WHITE, COLOR_BLUE);
    colour_terminal = 1;
    attrset(COLOR_PAIR(1));        /* I will use black on white */
    bkgd(' ');
    if (!curses_activated) atexit(close_curses);
    curses_activated = 1;
    measure_screen();
#endif
    term_enabled = 1;
    return 0;
}

void term_close(void)
{
/*
 * Note here and elsewhere in this file that I go "fflush(stdout)" before
 * doing anything that may change styles or options for stream handling.
 */
    fflush(stdout);
#ifdef __WIN32
    if (term_enabled)
    { if (have_windows_console)
      { SetConsoleMode(stdin_handle, stdin_attributes);
        SetConsoleMode(stdout_handle, stdout_attributes);
/*
 * I restore the screen content and cursor position to the state they were in
 * when I started up.
 */
        WriteConsoleOutputCharacter(stdout_handle, (LPCTSTR)save_char, save_char_count,
                                    topleft, &save_char_count);
        WriteConsoleOutputAttribute(stdout_handle, save_attribute, save_attribute_count,
                                    topleft, &save_attribute_count);
        SetConsoleCursorPosition(stdout_handle, csb.dwCursorPosition);
      }
    }
#else
    close_curses();
#endif
    term_enabled = 0;
}

#ifdef __WIN32
static INPUT_RECORD keyboard_buffer[1] = {{0}};
#endif

/*
 * term_getchar() will block until the user has typed something. I will use
 * this place as where I unravel various funny escape sequences that
 * stand for uses of control keys. For all cases I will hand back an 8-bit
 * "basic character", but I will then OR in 0x100 if ALT was pressed with it
 * and 0x200 if it is not a simple key but a value returned to indicate a
 * function key, arrow key etc etc. Regardless of the meaning of bits
 * ORd in I will hand back EOF in some boundary cases. When using a Unix-
 * style terminal (rather than Windows) I will just ignore invalid or
 * unrecognized escape systems sent by the lowever level terminal drivers.
 *
 * I WILL WANT A NON_BLOCKING VERSION TOO. So I will have a flag
 * called "blocking" that determines the behaviour here.
 */

#define TERM_UP     'A'
#define TERM_DOWN   'B'
#define TERM_RIGHT  'C'
#define TERM_LEFT   'D'
#define TERM_DELETE 'x'
#define TERM_HOME   '1'
#define TERM_END    '2'
#define TERM_INSERT 'y'

#define TERM_BACK   '<'
#define TERM_PRIOR  '^'
#define TERM_NEXT   'v'

static int blocking = 0;

static int term_getchar(void)
{
#ifdef __WIN32
    DWORD n;
    int down, key, ascii, ctrl;
    for (;;)
    {
/*
 * I need to bother myself with repeat-counts. So in general there
 * has been a call to inspect the keyboard before. If, after processing that
 * I has a keyboard event with a residual repeat-count left over I will
 * just have to handle that. Otherwise I need to call ReadConsoleInput to
 * get some more. If that call fails I will return EOF as an error indication.
 */
        if (keyboard_buffer[0].EventType != KEY_EVENT ||
            keyboard_buffer[0].Event.KeyEvent.wRepeatCount == 0)
        {   if (!blocking)
            {   DWORD pending;
/*
 * If blocking is false I will check to see if there are any events
 * available before I try to read one.
 */
                GetNumberOfConsoleInputEvents(stdin_handle, &pending);
                if (pending == 0) return EOF;
            }
            if (!ReadConsoleInput(stdin_handle, keyboard_buffer, 1, &n))
                return EOF;
        }
/*
 * By the time I get here keyboard_buffer will hold an event. It might be
 * one of a range of sorts! At present I only do anything at all with KEY
 * events, but I could potentially look for mouse activity or windows
 * size changes.
 */
        switch (keyboard_buffer[0].EventType)
        {
    default:              /* Ignore non-keyboard event */
            continue;
    case KEY_EVENT:
    	    keyboard_buffer[0].Event.KeyEvent.wRepeatCount--;
    	    down = keyboard_buffer[0].Event.KeyEvent.bKeyDown;
            if (!down) continue; /* discard KEY-UP events */
    	    key = keyboard_buffer[0].Event.KeyEvent.wVirtualKeyCode;
    	    ascii = keyboard_buffer[0].Event.KeyEvent.uChar.AsciiChar;
    	    ctrl = keyboard_buffer[0].Event.KeyEvent.dwControlKeyState;
/*
 * If Windows thinks that the key that has been hit corresponded to an
 * ordinary character than I will just return it. No hassle here! Well
 * not quite so easy after all. If ALT is held down at the same time as
 * the character I will or in the 0x100 bit.
 *
 * Ha Ha! "ascii==0" would apply in the case of "^@". By experiment the
 * notionally system independent key-code for "@" is 0xc0 (well I can worry
 * in case that is really for "'") so I test for that. Anyway at least
 * with my keyboard this lets "^@" get through!
 */
            if (key != 0x11) LOG("\nascii=%x VK=%x ctrl=%x\n", ascii, key, ctrl);
/*
 * Well more Ha Ha! The backspace key is reported as ASCII 8 with no CTRL, and
 * I want to return that as a command ket not as ^H.
 */
            if (key != 8 && (ascii != 0 || key == 0xc0))
            {   if (ctrl & (LEFT_ALT_PRESSED|RIGHT_ALT_PRESSED))
                    ascii |= 0x100;
                return ascii;
            }
/*
 * Now use the variable "ascii" to record the state of the ALT key.
 */
            if (ctrl & (LEFT_ALT_PRESSED|RIGHT_ALT_PRESSED)) ascii = 0x100;
            else ascii = 0;
/*
 * I map the Microsoft Key-Codes onto codes of my own. Observe that I do not
 * support anything like all of the possible keys here, and that I do not
 * detect SHIFT or CONTROL pressed in association with a function key. I will
 * extend the tables here later if I feel moved to, but getting compatibility
 * with the Unix-like case means I am unlikely to want to support every
 * possible feature.
 */
            switch (key)
            {
    default:    continue;     /* Ignore unknown keys */
    case VK_LEFT:
                return ascii | TERM_LEFT | 0x200;
    case VK_RIGHT:
                return ascii | TERM_RIGHT | 0x200;
    case VK_UP:
                return ascii | TERM_UP | 0x200;
    case VK_DOWN:
                return ascii | TERM_DOWN | 0x200;
    case VK_HOME:
                return ascii | TERM_HOME | 0x200;
    case VK_END:
                return ascii | TERM_END | 0x200;
    case VK_DELETE:
                return ascii | TERM_DELETE | 0x200;
    case VK_BACK:
                return ascii | TERM_BACK | 0x200;
    case VK_INSERT:
                return ascii | TERM_INSERT | 0x200;
    case VK_NEXT:
                return ascii | TERM_NEXT | 0x200;
    case VK_PRIOR:
                return ascii | TERM_PRIOR | 0x200;
            }
        }
    }
#else
    wint_t wc;
    if (blocking) nodelay(stdscr, FALSE);
    if (get_wch(&wc) == ERR) { if (blocking) nodelay(stdscr, TRUE); return -1; }
    if (blocking) nodelay(stdscr, TRUE);
    return (int)wc;
#endif
}

static void term_move(int y, int x)
{
#ifdef __WIN32
    COORD c;
    c.X = x;
    c.Y = y;
    SetConsoleCursorPosition(stdout_handle, c);
//  esc [ row ; col H
#else
    LOG("move %d %d\n", y, x);
    move(y, x);
    LOG("move done\n");
/*  putp(tgoto(cursor_address, x, y)); */
#endif
}



/****************************************************************************/


static void term_inverse(int n)
{   fflush(stdout);
#ifdef __WIN32
    SetConsoleTextAttribute(stdout_handle,
        n ? revAttributes : plainAttributes);
//  esc [ 7 m    sets inverse
//  esc [ 0 m    sets normal mode
#else
    if (n)
    {   /* White on Blue */
        LOG("set colour %d\n", colour_terminal);
        if (colour_terminal) attrset(COLOR_PAIR(2));
        else attrset(0);
    }
    else
    {   /* Normal will be Black on White */
        LOG("attrset(A_REVERSE)\n");
        attrset(COLOR_PAIR(1));
    }
#endif
}

int *memory = NULL;
int memoryp = 0, memorytop;

#define Pling(x) memory[x]

/*
 * This find a BCPL style string to match the C one given... This is a
 * misery. The main misery is that a BCPL string must start on a word
 * boundary, while C ones might well not. I use a little hash table to
 * create a BCPL-suitable match for any C string I have, This packs a length
 * code in at the start and converts to a BCPL-style word address.
 *
 * I think this is pretty HORRID. In the medium term (I hope it is not
 * just long term) I want to turn every function that takes a BCPL string
 * as an argument into one that takes a C string as its argument. Then I
 * will be able to get rid of this!
 */

#define HASH_SIZE 937u

static char *hash[HASH_SIZE];
static int   hashv[HASH_SIZE];

extern int getvec(int i);

int C(char *s)
{
    unsigned char *p = (unsigned char *)s;
    unsigned int h = 0;
    while (*p != 0) h = 169*h + *p++;
    h = h % HASH_SIZE;
    while (hash[h] != NULL &&
           strcmp(hash[h], s) != 0) h = (h + 1) % HASH_SIZE;
    if (hash[h] == NULL)
    {   int n = strlen(s);
        int w1 = getvec((n+5)/4);
        char *w = (char *)&Pling(w1);
        if (w1 == 0)
        {   fprintf(stderr, "No memory available\n");
            exit(0);
        }
        strcpy(w+1, s);
        *w = n;
        hashv[h] = w1;
    }
    return hashv[h];
}


/*
 * B2C will give me a native C address of a string
 */

unsigned char *B2C(int s)
{
    return (unsigned char *)&Pling(s);
}

int GETBYTE(int s, int i)
{
    return ((unsigned char *)&Pling(s))[i];
}

void PUTBYTE(int s, int i, int c)
{
    ((unsigned char *)&Pling(s))[i] = (unsigned char)c;
}

/*
 * The main text buffer (and the block/fold/undo buffers that hold copies
 * of text) is now one 32-bit cell per character, indexed by character
 * position rather than by byte.  All other buffers (screen lines, prompt
 * and query strings, tab/ruler lines, ...) stay byte-packed as before.
 * wad is a word index into memory[], as for GETBYTE/PUTBYTE.
 */
int textspace;  /* tentative; the real declaration follows below */
#define TEXTGET(wad, i) ((uint32_t *)(memory + (wad)))[i]
#define TEXTPUT(wad, i, c) ((uint32_t *)(memory + (wad)))[i] = (uint32_t)(c)
/* Screen-line cells (linmap / scrmap rows) are now also one 32-bit word
 * per screen column: low 24 bits = code point to display, top byte =
 * flags (SCREEN_INVERSE).  SCREEN_CONT marks the second column of a
 * double-width character. */
#define SCREEN_INVERSE  0x01000000
#define SCREEN_CONT     0xFFFFFFFFu
#define SCREENGET(wad, i) ((uint32_t *)(memory + (wad)))[i]
#define SCREENPUT(wad, i, c) ((uint32_t *)(memory + (wad)))[i] = (uint32_t)(c)
/* Read a character from a screen line, whose source may be the 32-bit
 * text buffer or an ordinary byte-packed buffer. */
static int GETCELL(int ad, int i)
{
    return ad == textspace ? (int)TEXTGET(ad, i) : GETBYTE(ad, i);
}

/*
 * B2S copies to a C string, getting rid of the initial length code and
 * adding a C terminating nul.
 */

char stringbuf1[256];
char stringbuf2[256];

char *B2S(int bs, char *cs)
{
    unsigned char *p = B2C(bs);
    int n = *p++;
    memcpy(cs, p, n);
    cs[n] = 0;
    return cs;
}


#define B2S1(a) B2S((a), stringbuf1)
#define B2S2(a) B2S((a), stringbuf2)
/*
 * The next two are very similar but they try to help map file-names
 * in a way mainly intended to help on cygwin...
 */
#define B2F1(a) b2c_Fstr((a), stringbuf1)
#define B2F2(a) b2c_Fstr((a), stringbuf2)

/*
 * I want to fix the code for '\n' within internal working so that if
 * any silly system uses other than '\n' == 10 I am not bitten.
 */
#define ctrl(x) ((x) & 31)


/* 32-bit text cells: low 24 bits = Unicode code point (<= 0x10FFFF),
 * top byte = flags.  Synthetic editor characters use TEXT_SPECIAL in
 * the top byte, so they no longer collide with any real code point. */
#define TEXT_SPECIAL   0x01000000
#define CH_LINE        0x0a
#define ESCAPE         0x1b
#define CH_SOFTSPACE   (TEXT_SPECIAL|0x81)
#define CH_SOFTHYPHEN  (TEXT_SPECIAL|0x82)
#define CH_INVISHYPHEN (TEXT_SPECIAL|0x83)
#define CH_BOF         (TEXT_SPECIAL|0x85)
#define CH_SOFTLINE    (TEXT_SPECIAL|0xfd)
#define CH_LINEEND     (TEXT_SPECIAL|0xfd)
#define CH_PAGEBREAK   (TEXT_SPECIAL|0xfe)
#define CH_EOF         (TEXT_SPECIAL|0xff)

/* Encode one Unicode code point as UTF-8. */
static void write_utf8(FILE *f, int cp)
{
    if (cp < 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = '?';
    if (cp < 0x80) fputc(cp, f);
    else if (cp < 0x800) { fputc(0xC0 | (cp >> 6), f); fputc(0x80 | (cp & 0x3F), f); }
    else if (cp < 0x10000) { fputc(0xE0 | (cp >> 12), f); fputc(0x80 | ((cp >> 6) & 0x3F), f); fputc(0x80 | (cp & 0x3F), f); }
    else { fputc(0xF0 | (cp >> 18), f); fputc(0x80 | ((cp >> 12) & 0x3F), f); fputc(0x80 | ((cp >> 6) & 0x3F), f); fputc(0x80 | (cp & 0x3F), f); }
}
/* Write one text-buffer cell as file output (UTF-8), translating the
 * synthetic editor characters back to printable file characters. */
static void write_text_cell_utf8(FILE *f, int cell)
{
    if (cell == CH_LINE || cell == CH_LINEEND || cell == CH_SOFTLINE || cell == CH_PAGEBREAK) fputc(10, f);
    else if (cell == CH_SOFTSPACE) fputc(' ', f);
    else if (cell == CH_SOFTHYPHEN) fputc('-', f);
    else if ((cell & TEXT_SPECIAL) == 0) write_utf8(f, cell);
    /* CH_BOF, CH_EOF, CH_INVISHYPHEN and other specials: no file output */
}


void block_readfile();
int notbrowse();
int blockisok();
int checkblock();
void block_writefile();
void block_delete();
void block_op(int delsrc);
int block_copy();
int block_move();
void block_fold();
void block_unfold();
int eol(int c);
int alphanum(int c, int eol_is_alph);
int lowerp(int c);
int upperp(int c);
int whitep(int c);
void block_wordright();
int checkbof();
void block_endwordleft();
void block_delword();
void block_wordleft();
void screen_init(int charvec, int vecvec);
void scr_finish();
void scr_updateline(int n, int wad, int bad, int ty);
void scr_jumbled();
void scr_redraw();
void scr_saveline(int n, int v);

typedef void no_args(void);
typedef int no_args_result(void);
typedef void one_arg(int);
typedef int one_arg_result(int);
typedef void two_args(int, int);
typedef void three_args(int, int, int);

void fn1_clr(int n);
void fn1_jumble(int n);
void fn1_move(int src, int dst);

three_args *scr_hardscroll_hint;
void initial_scr_hardscroll_hint(int dirn, int top, int bot);

void scr_dolineupdates();
void scr_wrch(int c);
int scr_doline(int n);
int formline(int n);
int hexch(int c);
int checkmarks(int n, int src);
void scr_curpos();
void escape_menu();
int form_escapecode(int c);
void edit_obey_escapecode(int c);
void replacement(int, int, int);
void find(int ty);
void edit_obey_help();
void help_menu();
void help_ctl();
void help_block();
void help_tabs();
void help_find();
void help_markers();
void help_ruler();
void wsmain(int defaultinit, int otherinit, int initstring);
void set_window_limits();
int other_t_t_s_l();
void print_main_menu();
void edit_rdch_obey();
struct meta_save *sys_inlevel();
int meta_rdch();
int meta_endstream(int endroutine_number, int parm);
void meta_killkbd(void);
int meta_keywaiting();
int meta_keywait(int time);
void meta_chars(int wad, int bad, int len, int ctlprefix);
void meta_string(int s, int ctlprefix);
int meta_file(int filename, int complain);
int meta_filerdch();
int metanextc(FILE *i);
void meta_filekillkbd(void);
int meta_filekeywaiting();
int meta_filekeywait(int time);
void setupsave(struct meta_save *save);
void edit_obey_main(int c);
void filetop_message();
void ins_ch_line(int eolchar);
void cur_del_check_ch_line(no_args *delcharop);
void quick_menu();
void menu1();
void edit_obey_quick();
void edit_obey_tab(int indent);
void ws_carriage_return(int eolchar);
int browsemode();
void justify_line();
int wrap(one_arg *newline_op, int left);
int lineend(int c);
int fileend(int c);
int whitespace(int c);
int paraend(int c);
int _valof0(int *arg0);
void paragraph_justify();
int screeninc(int ch, int pos);
int screenpos(int filepos);
void cur_vertical(no_args *cur_up_or_down);
void block_menu();
void edit_obey_block();
void killmarkers();
void onscreen_menu();
void menu2();
void menu3();
void menu4();
void menu5();
void edit_obey_onscreen();
void print_menu();
void edit_obey_print();
void send_line_to_process(int send_routine);
void send_block_to_process();
int check_processes_for_output();
void receive_process_output(int buffer, int len, int maxlen);
void help_processbuf();
void swapbufs();
int split_is_allowed();
void edit_obey_split();
void edit_obey_swap();
void initialise_toggles();
void help_split();
void error(int string, int a1, int a2, int a3, int a4, int a5, int a6);
void statusline(int s, int a1, int a2, int a3, int a4, int a5, int a6);
void message(int s, int a1, int a2, int a3, int a4, int a5, int a6);
int checkint();
void cmd_init(int v);
void cmd_simple(int lev, int mes, int a1, int a2, int a3, int a4, int a5);
void cmd_finish();
void cmdinternal_unwindline();
int cmd_query(int inbuf, int lim, int answbuf, int mes, int ty);
int request_filename(int inbuf, int prompt);
void request_helplevel();
int popupmenu(int mes1, int mes2, int mes3, no_args *menu);
int show_menu(int mes3, no_args *menu);
int cmd_query_numeric(no_args *menu, int prompt);
void build_tabline();
void sys_init(int v);
void sys_finish();
void sys_videoinit();
int scr_cleareol();

no_args_result *sys_rdch;
int initial_sys_rdch(void);

no_args *sys_killkbd;
void initial_sys_killkbd(void);

no_args_result *sys_keywaiting;
int initial_sys_keywaiting(void);

one_arg_result *sys_keywait;
int initial_sys_keywait(int t);

FILE *sys_findinput(int a);
FILE *sys_findoutput(int a);
int sys_filerdch();
void start();
int process_dstname();
int uppercase(int c);
int sysrand_read(FILE *scb, int wad, int bad, int blckno);
void sysrand_write(FILE *scb, int wad, int bad, int blckno, int len);
int sys_renameobj(char *fromfile, char *tofile);
void sysrand_end(int name, int ty);
void new_narrow_offset();
int text_init(int sourcename, int space, int size, int destname);
void text_dbufinit(int dspace, int dsize);
void text_finish(int filename, int ty);
void ensure(int space);
int nextline(int l);
int _valof1(int *arg0, int *arg1, int *arg2);
void err(int n, int nn);
int prevline(int l);
int _valof2(int *arg0, int *arg1, int *arg2);
void textpush(int c);
int textpop(int single);
int textpop1();
void textditto();
void cant_rewind(int last_dead_line);
void cur_up();
void cur_down();
void cur_left();
void cur_right();
void cur_inschar(int c);
void cur_delchar();
void cur_delchar_backwards();
void cur_replacechar(int c);
void text_update();
void text_updateline(int scrline, int wad, int pos, int next, int xtype);
void text_delline();
void cur_endofline();
void cur_marker(int m);
void text_forw_bra_search();
void text_back_bra_search();
int _valof3(int *arg0, int *arg1, int *arg2, int *arg3, int *arg4);
int cur_moveto(int line, int col, int mes);
void ws_os_call(int a);
void clean_screen();
int wspl(int heap);
int wspl2(int heap, int arg);

int alt  = 0;
int at_text_end  = 0;
int byte_ad  = 0;
int delbuf  = 0;
int delhd  = 0;
int delsize  = 0;
int deltl  = 0;
int highlighted  = 0;
int invblock  = 0;
int keybuf  = 0;
int keyinptr  = 0;
int keyoutptr  = 0;
int lastmark  = 0;
int lbuf_xtop  = 0;
int line_xtop  = 0;
int meta_ctlprefix  = 0;
int meta_len  = 0;
typedef struct meta_save
{
   struct meta_save *chain;
   int ctlprefix;
   int len;
   int bad;
   int wad;
   FILE *file;
   one_arg_result *keywait;
   no_args_result *keywaiting;
   no_args *killkbd;
   no_args_result *rdch;
} meta_save;
meta_save *meta_savevec  = NULL;
int meta_wad = 0;
FILE *meta_wad_file  = NULL;
int meta_bad  = 0;
int old_text_top_vis_line  = 0;
int outptr_vec  = 0;
int result2  = 0;
int screen_x_of_query_cur  = 0;
int screen_y_of_query_cur  = 0;
int scrmap  = 0;
int type  = 0;
int word_ad  = 0;
int wspl_status  = 0;
int blcksize = 0;
int browse = 0;
int displaycol = 0;
int escapetwid = 0;
int filecol = 0;
int fileline = 0;
int find_lastop = 0;
int folded_block = 0;
int folded_len = 0;
int helplevel = 0;
int highlight_split = 0;
int interrupt = 0;
int kosher_files = 0;
int left_margin = 0;
int line_spacing = 0;
int line_updated = 0;
int lines_rolled_past = 0;
int linmap = 0;
int log_dat = 0;
int marker_alternate = 0;
int marker_hidden = 0;
int marker_name = 0;
int marker_x = 0;
int marker_y = 0;
int meta_lisp_allowed = 0;
int name_dst = 0;
int narrow_flip_char = 0;
int narrow_screen_before = 0;
int narrow_screen_offset = 0;
int o_colinc = 0;
int o_highlightblock = 0;
int o_highlightcur = 0;
int os_call_char = 0;
typedef struct other
{
  int textspace;
  int textmax;
  int textend;
  int textcur;
  int textsp;
  int textstart;
  int displaycol;
  int fileline;
  int filecol;
  int text_top_scr_line;
  int text_bot_scr_line;
  int insertmode;
  int document;
  int source_filename;
  int browse;
  int updated;
  FILE *scb_src;
  FILE *scb_dst;
  int name_dst;
  int scb_src_ptr;
  int scb_dst_ptr;
  int text_top_vis_line;
  int srcname_not_dstname;
  int lines_rolled_past;
  int wordwrap;
  int justify;
  int varitabs;
  int hyphhelp;
  int softhyph;
  int printdisp;
  int pagebreak;
  int bracket;
  int foldedblock;
  int folded_len;
  int marker_x;
  int marker_y;
  int twid;
  int marker_x_16;
  int marker_y_16;
} other;
other *otherbuf = NULL;
int pf_keys = 0;
int pf_keys_len = 0;
int pf_keys_upb = 0;
int process_inbuf = 0;
int processbufallowed = 0;
int qbuf_file = 0;
int qbuf_find = 0;
int qbuf_line = 0;
int qbuf_opt = 0;
int qbuf_repl = 0;
int random_files = 0;
int right_margin = 0;
int rptstop = 0;
int ruler_scr_line = 0;
int rulerbuf = 0;
int save_scroll = 0;
FILE *scb_dst = NULL;
int scb_dst_ptr = 0;
FILE *scb_src = NULL;
int scb_src_ptr = 0;
int scr_y_of_split = 0;
int screen_mode = 0;
int screen_x_of_file_cur = 0;
int screen_y_of_file_cur = 0;
int screencornerallowed = 0;
int scroll_bot_line = 0;
int scroll_top_line = 0;
int showctlchars = 0;
int showmarkers = 0;
int source_filename = 0;
int splitallowed = 0;
int srcname_not_dstname = 0;
int statusbuf = 0;
int t_bracket = 0;
int t_column = 0;
int t_directory = 0;
int t_document = 0;
int t_editing = 0;
int t_hyphhelp = 0;
int t_insertmode = 0;
int t_justify = 0;
int t_marrel = 0;
int t_pagebreak = 0;
int t_printdisp = 0;
int t_ruler = 0;
int t_softhyph = 0;
int t_split = 0;
int t_tabindent = 0;
int t_varitabs = 0;
int t_wordwrap = 0;
int tabbuf = 0;
int text_bot_scr_line = 0;
int text_top_scr_line = 0;
int text_top_vis_line = 0;
int text_update_info = 0;
int textcur = 0;
int textend = 0;
int textmax = 0;
int textsp = 0;
int textstart = 0;
int totwid = 0;
int twid = 0;
int updated = 0;


typedef int fnptr();

void init(int argc, char *argv[]);

int getvec(int i)
{
  int r = memoryp;
  memoryp += i+1;
  if (memoryp >= memorytop)
  {   fprintf(stderr, "No memory available\n");
      exit(0);
  }
  return r;
}

void freevec(int i)
{
/*
  char *p = (char *)((int)&Pling(i) - PADDING);
  free((void *)p);
  return 0;
*/
}

#ifdef DEBUG

/*
 * The following two are here so I can stick them in in almost arbitrary
 * places to get a way of tracking my execution paths. They are NOT very
 * pleasany and I hope not to need to use them!
 */

#define XX { fprintf(stderr, "^^Line %d\n", __LINE__); fflush(stderr); }
#define ZZ LOG("@Line %d\n", __LINE__);

#else

#define XX
#define ZZ

#endif

/*
 * In due course formf will be made obsolete as I am able to use
 * sprintf instead, but until I am ready to do that I have a version
 * here all in C.
 */

unsigned char *formbuff;
int formptr,formmax;

void mywrch(int c)
{
    if (formptr != formmax) formbuff[formptr++] = c;
}

void mywrited(int n, int d)
{
    char b[16], *p;
    checkresult(snprintf(b, sizeof(b), "%-*d", d, n), sizeof(b), __LINE__);
    for (p=b; *p!=0; p++) mywrch(*p);
}


void formf(int v, int init, int maxp, int s1, ...)
{
    unsigned char *s = B2C(s1);
    char b[256], *p;
    int i, n = *(unsigned char *)s;
    va_list a;
    formbuff = B2C(v);
    formptr = init;
    formmax = maxp;
    va_start(a, s1);
    for (i=1; i<=n; i++)
    {   int c = s[i];
        int n, w;
        if (c != '%') mywrch(s[i]);
        else switch(s[++i])
        {
    default:
           mywrch(s[i]);
           continue;
    case 'S': case 's':
           n = va_arg(a, int);
           for (p=B2S1(n); *p!=0; p++) mywrch(*p);
           continue;
    case 'T': case 't':
           w = s[++i];
           w = ('0' <= w && w <= '9') ? w - '0' : 10 + tolower(w) - 'a';
           n = va_arg(a, int);
           checkresult(snprintf(b, sizeof(b), "%-*s", w & 0x127, B2S1(n)), sizeof(b), __LINE__);
           for (p=b; *p!=0; p++) mywrch(*p);
           continue;
    case 'C': case 'c':
           n = va_arg(a, int);
           mywrch(n);
           continue;
    case 'I': case 'i':
           w = s[++i];
           w = ('0' <= w && w <= '9') ? w - '0' : 10 + tolower(w) - 'a';
           n = va_arg(a, int);
           checkresult(snprintf(b, sizeof(b), "%-*d", w, n), sizeof(b), __LINE__);
           for (p=b; *p!=0; p++) mywrch(*p);
           continue;
    case 'N': case 'n':
           n = va_arg(a, int);
           checkresult(snprintf(b, sizeof(b), "%d", n), sizeof(b), __LINE__);
           for (p=b; *p!=0; p++) mywrch(*p);
           continue;
    case 'U': case 'u':
           w = s[++i];
           w = ('0' <= w && w <= '9') ? w - '0' : 10 + tolower(w) - 'a';
           n = va_arg(a, int);
           checkresult(snprintf(b, sizeof(b), "%*u", w, n), sizeof(b), __LINE__);
           for (p=b; *p!=0; p++) mywrch(*p);
           continue;
    case '$':
           n = va_arg(a, int);
           continue;
        }
    }
    return;
}


FILE *Finput = 0, *Foutput = 0;

void sys_sleep(int millsecs)
{
#ifdef __WIN32
    Sleep(millsecs);
#else
    struct timespec tt;
    tt.tv_sec = 0;
    tt.tv_nsec = 1000000*millsecs;
    nanosleep(&tt, NULL);
#endif
}

#ifdef __WIN32

static void get_home_directory(char *b)
{
    char *w, drive[20], path[255];
    w = getenv("HOMEDRIVE");  /* eg "C:" */
    if (w == NULL) w = "C:";
    strcpy(drive, w);
    w = getenv("HOMEPATH");  /* eg "\Users\somebody" */
    if (w == NULL) w = "";   /* default to root of HOMEDRIVE */
    strcpy(path, w);
    checkresult(snprintf(b, 255, "%s%s\\", drive, path), 255, __LINE__);
}

static void get_users_home_directory(char *b)
{
    char *w, drive[20], path[255], user[256];
    strcpy(user, b);
    w = getenv("HOMEDRIVE");  /* eg "C:" */
    if (w == NULL) w = "C:";
    strcpy(drive, w);
    w = getenv("HOMEPATH");  /* eg "\Users\somebody" */
    if (w == NULL) w = "";   /* default to root of HOMEDRIVE */
    strcpy(path, w);
    w = path + strlen(path);
/*
 * Well what I just got was my OWN home path, so I will scan back and
 * remove eveything from the final "\" in it, leaving eg "\Users"
 */
    while (w != path)
    {   if (*w == '\\' || *w == '/')
        {   *w = 0;
            break;
        }
        w--;
    }
/*
 * Note well that the user name that must be cited here may NOT be just the
 * visible external use name. It is whatever Windows has used on the path to
 * where it keeps that user's documents.
 */
    checkresult(snprintf(b, 255, "%s%s\\%s\\", drive, path, user), 255, __LINE__);
}

#else

#include <pwd.h>

static void get_home_directory(char *b)
{
    int i;
    struct passwd *pw = getpwuid(getuid());
    if (pw == NULL)
    {   strcpy(b, "./");
        return;
    }
    strcpy(b, pw->pw_dir);
    i = strlen(b);
/* I ensure that the directory name ends in a "/" */
    if ( b[i-1] != '/')
    {   b[i-1] = '/';
        b[i] = 0;
    }
}

static void get_users_home_directory(char *b)
{
    int i;
    struct passwd *pw = getpwnam(b);
    if (pw != NULL)
    {   strcpy(b, pw->pw_dir);
        i = strlen(b);
        if ( b[i-1] != '/')
        {   b[i++] = '/';
            b[i] = 0;
        }
    }
    else strcpy(b, "./");    /* use current directory if getpwnam() fails */
}

#endif

/* b2c_Fstr converts a BCPL string to a C character string.
 * It allows for some minimal adjustment of filenames:
 *
 *    \               -> / throughout
 *    ~/xxx           users home directory
 *    $www/xxx        expand the environment variable www
 *    d:/xxx          -> /cygdrive/d/xxx if under cygwin
 *    /cygdrive/d/xxx -> d:/xxx if windows but not cygwin!
 *    /c/xxx          -> c:\xxx since I give myself /c and /d as cygwin
 *                       symbolic links to /cygdrive/c and /cygdrive/d!
 * It also turns a symbolic link into the name of the file referenced.
 */

static char chbuf5[256];

char *b2c_Fstr(int bstr, char *cstr)
{  unsigned char *bp = B2C(bstr);
   char *p = &chbuf5[0];
   int len = *bp++;
   if (bstr==0) return 0;
   while (len--) *p++ = *bp++;
   *p = 0;
   for (p=&chbuf5[0]; *p!=0; p++)
      if (*p == '\\') *p = '/';
   if (chbuf5[0] == '~')
   {   char user[256];
       char *ep = &user[0];
       for (p=&chbuf5[1]; (*p!=0 && *p!='/'); p++) *ep++ = *p;
       *ep = 0;
       if (user[0] == 0) get_home_directory(user);
       else get_users_home_directory(user);
       checkresult(snprintf(cstr, 255, "%s%s", user, p), 255, __LINE__);
   }
   else if (chbuf5[0] == '$')
   {   char envvar[256];
       char *ep = &envvar[0];
       for (p=&chbuf5[1]; (*p!=0 && *p!='/'); p++) *ep++ = *p;
       *ep = 0;
       ep = getenv(envvar);
       if (ep == NULL) ep = "";
       checkresult(snprintf(cstr, 255, "%s%s", ep, p), 255, __LINE__);
   }
#ifdef __CYGWIN__
   else if (chbuf5[0] != 0 &&
            chbuf5[1] == ':' &&
            chbuf5[2] == '/')
   {   checkresult(snprintf(cstr, 255, "/cygdrive/%c/%s", chbuf5[0], &chbuf5[3]), 255, __LINE__);
   }
#else
#ifdef __WIN32
   if (strncmp(chbuf5, "/cygdrive/", 10) == 0 &&
       chbuf5[10] != 0 &&
       chbuf5[11] == '/')
   {   checkresult(snprintf(cstr, 255, "%c:/%s", chbuf5[10], &chbuf5[12]), 255, __LINE__);
   }
   else if (chbuf5[0]=='/' && chbuf5[1]!=0 && chbuf5[2]=='/')
   {   checkresult(snprintf(cstr, 255, "%c:/%s", chbuf5[1], &chbuf5[3]), 255, __LINE__);
   }
#endif
#endif
   else strcpy(cstr, chbuf5);
#ifdef __WIN32
/* Well on native windows I will convert "/" to "\" */
   for (p = cstr; *p!=0; p++)
       if (*p == '/') *p = '\\';
#endif
#if !defined NO_LINKS
   struct stat w;
   if (lstat(cstr, &w) != 0 ||
       !S_ISLNK(w.st_mode)) return cstr;
   char linkname[1000];
   memset(linkname, 0, sizeof(linkname)); // readlink does not append nul.
   checkresult(readlink(cstr, linkname, sizeof(linkname)), 1000, __LINE__);
   strcpy(cstr, linkname);
#endif // NO_LINKS
   return cstr;
}


/* end of blib.c */

void error0(int string)
{
    error(string, 0, 0, 0, 0, 0, 0);
}

void error1(int string, int a1)
{
    error(string, a1, 0, 0, 0, 0, 0);
}

void error2(int string, int a1, int a2)
{
    error(string, a1, a2, 0, 0, 0, 0);
}

void error3(int string, int a1, int a2, int a3)
{
    error(string, a1, a2, a3, 0, 0, 0);
}

void error4(int string, int a1, int a2, int a3, int a4)
{
    error(string, a1, a2, a3, a4, 0, 0);
}

void error5(int string, int a1, int a2, int a3, int a4, int a5)
{
    error(string, a1, a2, a3, a4, a5, 0);
}

void error6(int string, int a1, int a2, int a3, int a4, int a5, int a6)
{
    error(string, a1, a2, a3, a4, a5, a6);
}

void message0(int string)
{
    message(string, 0, 0, 0, 0, 0, 0);
}

void message1(int string, int a1)
{
    message(string, a1, 0, 0, 0, 0, 0);
}

void message2(int string, int a1, int a2)
{
    message(string, a1, a2, 0, 0, 0, 0);
}

void message3(int string, int a1, int a2, int a3)
{
    message(string, a1, a2, a3, 0, 0, 0);
}

void message4(int string, int a1, int a2, int a3, int a4)
{
    message(string, a1, a2, a3, a4, 0, 0);
}

void message5(int string, int a1, int a2, int a3, int a4, int a5)
{
    message(string, a1, a2, a3, a4, a5, 0);
}

void message6(int string, int a1, int a2, int a3, int a4, int a5, int a6)
{
    message(string, a1, a2, a3, a4, a5, a6);
}

void cmd_simple0(int lev, int string)
{
    cmd_simple(lev, string, 0, 0, 0, 0, 0);
}

void cmd_simple1(int lev, int string, int a1)
{
    cmd_simple(lev, string, a1, 0, 0, 0, 0);
}

void cmd_simple2(int lev, int string, int a1, int a2)
{
    cmd_simple(lev, string, a1, a2, 0, 0, 0);
}

void cmd_simple3(int lev, int string, int a1, int a2, int a3)
{
    cmd_simple(lev, string, a1, a2, a3, 0, 0);
}

void cmd_simple4(int lev, int string, int a1, int a2, int a3, int a4)
{
    cmd_simple(lev, string, a1, a2, a3, a4, 0);
}

void cmd_simple5(int lev, int string, int a1, int a2, int a3, int a4, int a5)
{
    cmd_simple(lev, string, a1, a2, a3, a4, a5);
}

void statusline0(int string)
{
    statusline(string, 0, 0, 0, 0, 0, 0);
}

void statusline1(int string, int a1)
{
    statusline(string, a1, 0, 0, 0, 0, 0);
}

void statusline2(int string, int a1, int a2)
{
    statusline(string, a1, a2, 0, 0, 0, 0);
}

void statusline3(int string, int a1, int a2, int a3)
{
    statusline(string, a1, a2, a3, 0, 0, 0);
}

void statusline4(int string, int a1, int a2, int a3, int a4)
{
    statusline(string, a1, a2, a3, a4, 0, 0);
}

void statusline5(int string, int a1, int a2, int a3, int a4, int a5)
{
    statusline(string, a1, a2, a3, a4, a5, 0);
}

void statusline6(int string, int a1, int a2, int a3, int a4, int a5, int a6)
{
    statusline(string, a1, a2, a3, a4, a5, a6);
}


static int Aargc;
static char **Aargv;

void init(int argc, char *argv[])
{
    Aargc = argc;
    Aargv = (char **)argv;
    scr_hardscroll_hint = initial_scr_hardscroll_hint;
    sys_keywaiting = initial_sys_keywaiting;
    sys_keywait = initial_sys_keywait;
    sys_killkbd = initial_sys_killkbd;
    sys_rdch = initial_sys_rdch;
}



void block_readfile()
{
  {
    FILE *inputstream = Finput;
    int v;
    int inbuf;
    int reply;
    FILE *replyfile;
    v = getvec(10 * 3);

    inbuf = getvec(80 / 4);
    cmd_init(v);
    cmd_simple0(3, C("Use this command to read a file\n"));
    cmd_simple0(3, C("into the text at the current cursor position.\n"));
    reply = request_filename(inbuf, C("Name of file to read? "));
    cmd_finish();
    freevec(inbuf);
    if (reply == ctrl('U')) goto done;
    {
      int src = 0;
      int dst = 1;
      int c;
      do
      {
        {
          c = GETBYTE(qbuf_file, src);
          if (c == CH_LINE) break;
          PUTBYTE(v, dst, c);
          if (dst > 38 * (4)) break;
          src = src + 1;
          dst = dst + 1;
        }
      } while (1);
      PUTBYTE(v, 0, dst - 1);
      if (dst == 1) goto done;
      }
    message1(C("  Opening \"%S\" ...\n"), v);
    replyfile = sys_findinput(v);
    if (replyfile == NULL) {
        error1(C("Cannot find/open file \'%s\'"), v);
        goto done;
      }
    Finput = replyfile;
    message1(C("  Reading \"%S\" ...\n"), v);
    {
      int c;
      int cnt = 0;
      do
      {   c = sys_filerdch();
          cnt = cnt + 1;
          if (cnt == 100)
          {   (*sys_keywaiting)();
              cnt = 0;
              if (checkint()) break;
          }
          if (c == EOF) break;
          cur_inschar(c);
          cur_right();
      } while (1);
    }
    fclose(Finput);
    message0(C("  Done\n"));
    (*sys_keywait)(200);

done :   Finput = inputstream;
    freevec(v);
  }
}


int notbrowse()
{
  if (browse)
  {
    {
      error0(C("You are in BROWSE mode - text cannot be altered"));
      return 0;
    }
  }
  else
  {
    return 1;
  }

}


int blockisok()
{
    int bx = Pling(marker_x + 10);
    int b_y = Pling(marker_y + 10);
    int kx = Pling(marker_x + 11);
    int ky = Pling(marker_y + 11);
    return ( ky >= b_y &&
             b_y >= 0 &&
            (!(Pling(marker_hidden + 10))) &&
            (!(Pling(marker_hidden + 11))) &&
            ((t_column || ky == b_y) ? kx > bx : 1 ) &&
            (( Pling(marker_alternate + 10) ? Pling(marker_alternate + 11) :
               (!(Pling(marker_alternate + 11))) )) ? 1 : 0 );
}


int checkblock()
{
  {
    if (blockisok()) {
        Pling(marker_x + 14) = filecol;
        Pling(marker_y + 14) = fileline;
        Pling(marker_alternate + 14) = 0;
        Pling(marker_x + 13) = Pling(marker_x + 10);
        Pling(marker_y + 13) = Pling(marker_y + 10);
        Pling(marker_alternate + 13) = Pling(marker_alternate + 10);
        cur_marker(10);
        return 1;
      }
    error0(C("Block not well defined or <B> and <K> not set (use ^KB, ^KK)"));
    return 0;
  }
}

int textspace;

#define singleton(v, n) \
  ((v) == 0 ? ((v) = getvec(n)) : (v))

int _array0 = 0;

void block_writefile()
{
  if (checkblock()) {
      FILE *outputstream = Foutput;
      int v = singleton(_array0, 41);
      int inbuf = getvec(72 / 4);
      int reply;
      FILE *replyfile;
      cmd_init(v);
      cmd_simple0(3, C("The text between <B> and <K> will be written to a file\n"));
      reply = request_filename(inbuf, C("Name of file to write to? "));
      cmd_finish();
      if (reply == ctrl('U')) goto done;
      {
        int src = 0;
        int dst = 1;
        int c;
        do
        {
          {
            c = GETBYTE(qbuf_file, src);
            if (c == CH_LINE) break;
            if (dst > 38 * (4)) break;
            PUTBYTE(v, dst, c);
            dst = dst + 1;
            src = src + 1;
          }
        } while (1);
        PUTBYTE(v, 0, dst - 1);
        if (dst == 1) goto done;
        }
      message1(C("  Opening \"%S\" ...\n"), v);
      replyfile = sys_findoutput(v);
      if (replyfile == NULL) {
          error1(C("Cannot find/open/write to file \'%S\'"), v);
          goto done;
        }
      Foutput = replyfile;
      {
        int bx = Pling(marker_x + 10);
        int kx = Pling(marker_x + 11);
        int ky = Pling(marker_y + 11);
        int cnt = 0;
        if (t_column)
        {
          {
            do
            {
              {
                filecol = 0;
                message1(C("  Writing \"%S\" ...\n"), v);
                do
                {
                  {
                    int c = TEXTGET(textspace, (textcur + filecol));
                    if (filecol >= bx) write_text_cell_utf8(Foutput, c);
                    cnt = cnt + 1;
                    if (cnt == 100) {
                        (*sys_keywaiting)();
                        if (checkint()) goto inter;
                        cnt = 0;
                      }
                    if (c == CH_LINE || c >= CH_LINEEND) break;
                    cur_right();
                    if (filecol >= kx) {
                        putc(10, Foutput);
                        break;
                      }
                    }
                } while (1);
                if (fileline == ky) break;
                cur_down();
              }
            } while (1);
          }
        }
        else
        {
          {
            while (filecol != kx || fileline != ky)
            {
              {
                write_text_cell_utf8(Foutput, TEXTGET(textspace, (textcur + filecol)));
                cnt = cnt + 1;
                if (cnt == 100) {
                    (*sys_keywaiting)();
                    if (checkint()) goto inter;
                    cnt = 0;
                  }
                cur_right();
              }
            }
            ;
          }
        }

      }

inter :   fclose(Foutput);
      message0(C("  Done\n"));
      (*sys_keywait)(200);

done :   cur_marker(14);
      Foutput = outputstream;
      freevec(inbuf);
    }
  }


void block_delete()
{
  if (checkblock() && notbrowse()) {
      int bx = Pling(marker_x + 10);
      int b_y = Pling(marker_y + 10);
      int kx = Pling(marker_x + 11);
      int cnt = 99;
      Pling(marker_hidden + 10) = 1;
      Pling(marker_hidden + 11) = 1;
      message0(C("  Deleting block ...\n"));
      cur_marker(11);
      if (t_column)
      {
        {
          do
          {
            {
              do
              {
                {
                  int c = TEXTGET(textspace, (textcur + filecol));
                  if (c == CH_LINE || c >= CH_LINEEND) break;
                  if (filecol >= kx) break;
                  filecol = filecol + 1;
                }
              } while (1);
              do
              {
                {
                  if (filecol <= bx) break;
                  cur_left();
                  cur_delchar();
                }
              } while (1);
              textpush(CH_LINE);
              if (fileline == b_y) break;
              cur_up();
            }
          } while (1);
        }
      }
      else
      {
        {
          do
          {
            {
              if (Pling(marker_y + 10) == fileline &&
                  Pling(marker_x + 10) == filecol) break;
              cnt = cnt + 1;
              if (cnt == 100) {
                  cnt = 0;
                  (*sys_keywaiting)();
                  if (checkint()) break;
                  }
              cur_left();
              cur_delchar();
            }
          } while (1);
        }
      }

      textpush(0);
      cur_marker(14);
    }
  }


void block_op(int delsrc)
{
  if (checkblock()) {
      int bx = Pling(marker_x + 10);
      int kx = Pling(marker_x + 11);
      int ky = Pling(marker_y + 11);
      int cnt = 99;
      one_arg *cur_op = ( t_insertmode ? cur_inschar : cur_replacechar );
      int b;
      int blim = 4000000;
      int bptr = 0;
      {
        int spare = getvec(100);
        do
        {
          {
            b = getvec(blim + 1);
            if (b != 0) break;
            blim = blim - 300;
          }
        } while (blim > 500);
        freevec(spare);
      }
      if (b == 0) {
          error0(C("Memory too small - no block operations"));
          return;
        }
      message0(( delsrc ? C("  Moving block ...\n") : C("  Copying block ...\n") ));
      if (t_column)
      {
        {
          do
          {
            {
              filecol = 0;
              do
              {
                {
                  int c = TEXTGET(textspace, (textcur + filecol));
                  if (filecol >= bx) {
                      TEXTPUT(b, bptr, c);
                      bptr = bptr + 1;
                      if (bptr > blim) goto nospace;
                      }
                  if (c == CH_LINE || c >= CH_LINEEND) break;
                  if (filecol == Pling(marker_x + 15) &&
                      fileline == Pling(marker_y + 15)) goto folderr;
                  cur_right();
                  if (filecol >= kx) {
                      TEXTPUT(b, bptr, CH_LINE);
                      bptr = bptr + 1;
                      if (bptr > blim) goto nospace;
                      break;
                    }
                  }
              } while (1);
              if (fileline == ky) break;
              (*sys_keywaiting)();
              if (checkint()) goto done;
              cur_down();
            }
          } while (1);
        }
      }
      else
      {
        {
          do
          {
            {
              if (filecol >= kx && fileline >= ky) break;
              if (filecol == Pling(marker_x + 15) && fileline == Pling(marker_y + 15)) goto folderr;
              TEXTPUT(b, bptr, TEXTGET(textspace, (textcur + filecol)));
              bptr = bptr + 1;
              if (bptr >= blim) goto nospace;
              cnt = cnt + 1;
              if (cnt == 100) {
                  (*sys_keywaiting)();
                  if (checkint()) goto done;
                  cnt = 0;
                }
              cur_right();
            }
          } while (1);
        }
      }

      cur_marker(14);
      if (delsrc) block_delete();
      cur_marker(14);
      Pling(marker_hidden + 10) = 0;
      Pling(marker_hidden + 11) = 0;
      Pling(marker_x + 10) = filecol;
      Pling(marker_y + 10) = fileline;
      Pling(marker_alternate + 10) = 0;
      blim = bptr;
      bptr = 0;
      bx = filecol;
      if (t_column)
      {
        {
          do
          {
            {
              filecol = 0;
              do
              {
                {
                  int c = TEXTGET(textspace, (textcur + filecol));
                  if (filecol == bx) break;
                  if (c == CH_LINE || c >= CH_LINEEND) cur_inschar(' ');
                  cur_right();
                }
              } while (1);
              do
              {
                {
                  int c = TEXTGET(b, bptr);
                  bptr = bptr + 1;
                  if (bptr >= blim) goto done;
                  if (c == CH_LINE || c >= CH_LINEEND) break;
                  (*cur_op)(c);
                  cur_right();
                }
              } while (1);
              {
                int oldline = fileline;
                cur_down();
                if (oldline == fileline) {
                    int oldcol;
                    do
                    {
                      {
                        oldcol = filecol;
                        cur_right();
                      }
                    } while (oldcol != filecol);
                    cur_inschar(CH_LINE);
                    cur_right();
                  }
                }
            }
          } while (1);
        }
      }
      else
      {
        {
          while (bptr < blim)
          {
            {
              (*cur_op)(TEXTGET(b, bptr));
              cur_right();
              bptr = bptr + 1;
            }
          }
          ;
        }
      }


done :   freevec(b);
      Pling(marker_y + 11) = fileline;
      Pling(marker_x + 11) = filecol;
      Pling(marker_alternate + 11) = 0;
      cur_marker(14);
      return;

folderr :   freevec(b);
      error0(C("Block operation not allowed with fold inside block - cancelled"));
      cur_marker(14);
      return;

nospace :   freevec(b);
      error0(C("Block too big, use 2 smaller blocks"));
      cur_marker(14);
    }
  }


int block_copy()
{
  block_op(0);
  return 0;
}


int block_move()
{
  block_op(1);
  return 0;
}


void block_fold()
{
  {
    int smallblock;
    int bx = Pling(marker_x + 10);
    int kx = Pling(marker_x + 11);
    int ky = Pling(marker_y + 11);
    int cnt = 99;
    int b;
    int blim = 15000;
    int bptr = 0;
    if (!(blockisok())) {
        error0(C("Block not well defined, can't fold"));
        return;
      }
    if (Pling(marker_alternate + 10)) {
        error0(C("Cursor and block must be in same window to fold"));
        return;
      }
    if (Pling(marker_y + 15) >= 0) {
        message1(C("  Unfolding existing fold%s\n"),
                 (( t_split ? C(" in this window") : C("") )));
        block_unfold();
      }
    checkblock();
    {
      int spare = getvec(100);
      do
      {
        {
          b = getvec(blim + 1);
          if (b != 0) break;
          blim = blim - 300;
        }
      } while (blim > 500);
      freevec(spare);
    }
    if (b == 0) {
        error0(C("Memory too small - no block operations"));
        return;
      }
    message0(C("  Folding block ..."));
    if (t_column)
    {
      {
        do
        {
          {
            filecol = 0;
            do
            {
              {
                int c = TEXTGET(textspace, (textcur + filecol));
                if (filecol >= bx) {
                    TEXTPUT(b, bptr, c);
                    bptr = bptr + 1;
                    if (bptr > blim) goto nospace;
                    }
                if (c == CH_LINE || c >= CH_LINEEND) break;
                cur_right();
                if (filecol >= kx) {
                    TEXTPUT(b, bptr, CH_LINE);
                    bptr = bptr + 1;
                    if (bptr > blim) goto nospace;
                    break;
                  }
                }
            } while (1);
            if (fileline == ky) break;
            (*sys_keywaiting)();
            if (checkint()) goto done;
            cur_down();
          }
        } while (1);
      }
    }
    else
    {
      {
        do
        {
          {
            if (filecol >= kx && fileline >= ky) break;
            TEXTPUT(b, bptr, TEXTGET(textspace, (textcur + filecol)));
            bptr = bptr + 1;
            if (bptr >= blim) goto nospace;
            cnt = cnt + 1;
            if (cnt == 100) {
                (*sys_keywaiting)();
                if (checkint()) goto done;
                cnt = 0;
              }
            cur_right();
          }
        } while (1);
      }
    }

    cur_marker(14);
    smallblock = getvec(bptr + 1);
    if (smallblock == 0) goto nospace;
    {
      int i;
      for (i = 0; i <= bptr; i++)
      TEXTPUT(smallblock, i, TEXTGET(b, i));
    }
    folded_block = smallblock;
    folded_len = bptr;
    block_delete();

done :   Pling(marker_x + 15) = Pling(marker_x + 13);
    Pling(marker_y + 15) = Pling(marker_y + 13);
    Pling(marker_alternate + 15) = 0;
    freevec(b);
    return;

nospace :   error0(C("Not enough space to fold, sorry - operation cancelled"));
    freevec(b);
    cur_marker(14);
  }
}


void block_unfold()
{
  {
    one_arg *cur_op = ( t_insertmode ? cur_inschar : cur_replacechar );
    int b = folded_block;
    int bptr = 0;
    int blim = folded_len;
    int bx;
    Pling(marker_x + 14) = filecol;
    Pling(marker_y + 14) = fileline;
    Pling(marker_alternate + 14) = 0;
    if (Pling(marker_y + 15) < 0) {
        error1(C("Cannot unfold, no folded block%s"),
                 (( t_split ? C(" in this window") : C("") )));
        if (folded_block != 0)
           error5(C("Internal block.unfold [%n,-ve]->%n [%n,%n]->%n"),
                  Pling(marker_x + 15), folded_block,
                  otherbuf->marker_x, otherbuf->marker_y,
                  otherbuf->foldedblock);
        return;
      }
    if (folded_block == 0) {
        error5(C("Internal - block.unfold [%n,%n]->0 [%n,%n]->%n"),
               Pling(marker_x + 15), Pling(marker_y + 15),
               otherbuf->marker_x, otherbuf->marker_y,
               otherbuf->foldedblock);
        return;
      }
    Pling(marker_alternate + 15) = 0;
    cur_marker(15);
    bx = filecol;
    Pling(marker_y + 15) =  - 1;
    if (t_column)
    {
      {
        do
        {
          {
            filecol = 0;
            do
            {
              {
                int c = TEXTGET(textspace, (textcur + filecol));
                if (filecol == bx) break;
                if (c == CH_LINE || c >= CH_LINEEND) cur_inschar(' ');
                cur_right();
              }
            } while (1);
            do
            {
              {
                int c = TEXTGET(b, bptr);
                bptr = bptr + 1;
                if (bptr >= blim) goto done;
                if (c == CH_LINE || c >= CH_LINEEND) break;
                (*cur_op)(c);
                cur_right();
              }
            } while (1);
            {
              int oldline = fileline;
              cur_down();
              if (oldline == fileline) {
                  int oldcol;
                  do
                  {
                    {
                      oldcol = filecol;
                      cur_right();
                    }
                  } while (oldcol != filecol);
                  cur_inschar(CH_LINE);
                  cur_right();
                }
              }
          }
        } while (1);
      }
    }
    else
    {
      {
        while (bptr < blim)
        {
          {
            (*cur_op)(TEXTGET(b, bptr));
            cur_right();
            bptr = bptr + 1;
          }
        }
        ;
      }
    }


done:    freevec(b);
    cur_marker(14);
    folded_block = 0;
    folded_len = 0;
  }
}


int eol(int c)
{
  return c == CH_LINE || c >= CH_LINEEND;
}


int alphanum(int c, int eol_is_alph)
{
 if (eol(c)) return eol_is_alph;
 else
     return (('A' <= c && c <= 'Z') ||
             ('a' <= c && c <= 'z') ||
             ('0' <= c && c <= '9'));
}


int lowerp(int c)
{
  return 'a' <= c && c <= 'z';
}


int upperp(int c)
{
  return 'A' <= c && c <= 'Z';
}


int whitep(int c)
{
  return c == ctrl('I') || c == ' ';
}


void block_wordright()
{
  {
    int c = TEXTGET(textspace, (textcur + filecol));
    if (eol(c)) {
        cur_right();
        return;
      }
    {
      int low = lowerp(c);
      while (alphanum(c, 0))
      {
        {
          if (low && upperp(c)) break;
          cur_right();
          c = TEXTGET(textspace, (textcur + filecol));
          low = low || lowerp(c);
        }
      }
      ;
    }
    {
      int white = whitep(c);
      while (!(alphanum(c, 1)))
      {
        {
          if (white && !(whitep(c))) break;
          cur_right();
          c = TEXTGET(textspace, (textcur + filecol));
          white = white || whitep(c);
        }
      }
      ;
    }
  }
}


int checkbof()
{
  return fileline == 0 && filecol == 0;
}


void block_endwordleft()
{
  {
    int c;
    {
      int upper = 0;
      do
      {
        {
          cur_left();
          c = TEXTGET(textspace, (textcur + filecol));
          upper = upper || upperp(c);
          if (upper && lowerp(c)) {
              cur_right();
              return;
            }
          if (checkbof()) return;
          }
      } while (alphanum(c, 1));
    }
    {
      do
      {
        cur_left();
        c = TEXTGET(textspace, (textcur + filecol));
        if (checkbof()) return;
      } while (!(alphanum(c, 0)));
    }
    cur_right();
  }
}


void block_delword()
{
  {
    int c = TEXTGET(textspace, (textcur + filecol));
    int i = 0;
    int alph = alphanum(c, 0);
    if (eol(c)) {
        cur_delchar_backwards();
        return;
      }
    {
      int lower = lowerp(c);
      int white = whitep(c);
      while (!(alphanum(c, !(alph)) == !alph))
      {
        {
          if (lower && upperp(c)) break;
          if (white && !(whitep(c))) break;
          cur_right();
          c = TEXTGET(textspace, (textcur + filecol));
          lower = lower || lowerp(c);
          white = white || whitep(c);
          i = i + 1;
        }
      }
      ;
    }
    {
      int j;
      for (j = 1; j <= i; j++)
      cur_left();
    }
    {
      int j;
      for (j = 1; j <= i; j++)
      cur_delchar_backwards();
    }
    textpush(0);
  }
}


void block_wordleft()
{
  {
    int cur = filecol;
    int lcur;
    if (filecol == 0) {
        cur_left();
        return;
      }
    filecol = 0;
    do
    {
      {
        lcur = filecol;
        block_wordright();
      }
    } while (!(filecol >= cur));
    filecol = lcur;
  }
}


void screen_init(int charvec, int vecvec)
{
    int i, blankline = C("\n");
    linmap = charvec;
    save_scroll = getvec(2);
    Pling(save_scroll + 0) = 0;
    Pling(save_scroll + 1) = 0;
    Pling(save_scroll + 2) = 0;
    scrmap = getvec(ymax);
    for (i = 0; i <= ymax; i++) Pling(scrmap + i) = getvec(xmax + 1);
    line_updated = vecvec;
    word_ad = line_updated + ymax + 1;
    byte_ad = word_ad + ymax + 1;
    type = byte_ad + ymax + 1;
    line_xtop = type + ymax + 1;
    scr_jumbled();
    for (i = 0; i <= ymax; i++)
    {   Pling(line_updated + i) = 0;
        Pling(line_xtop + i) = xmax;
        Pling(word_ad + i) = blankline;
        Pling(byte_ad + i) = 1;
        Pling(type + i) = ( - 1);
    }
    screen_y_of_query_cur =  - 1;
    screen_x_of_file_cur = 0;
    screen_y_of_file_cur = 0;
}


void scr_finish()
{
  {
    {
      int i;
      for (i = 0; i <= ymax; i++)
      freevec(Pling(scrmap + i));
    }
    freevec(scrmap);
    freevec(save_scroll);
  }
}


void scr_updateline(int n, int wad, int bad, int ty)
{
    Pling(line_updated + n) = 1;
    Pling(word_ad + n) = wad;
    Pling(byte_ad + n) = bad;
    Pling(type + n) = ty;
}


void scr_jumbled()
{
    int i, j, fillch = ' ';
    sys_videoinit();
    for (i = 0; i <= ymax; i++)
    {   for (j = 0; j <= xmax; j++)
            SCREENPUT(Pling(scrmap + i), j, fillch);
    }
    for (i = 0; i <= ymax; i++) Pling(line_xtop + i) = xmax;
    for (i = 0; i <= ymax; i++) Pling(line_updated + i) = 1;
}


void scr_redraw()
{
    int i;
    for (i = 0; i <= ymax; i++)
        Pling(line_updated + i) = 1;
}


void scr_saveline(int n, int v)
{
    Pling(v + 0) = Pling(word_ad + n);
    Pling(v + 1) = Pling(byte_ad + n);
    Pling(v + 2) = Pling(type + n);
}


void fn1_clr(int n)
{
    if (n >= 0 && n <= ymax) 
    {   int i, thislinemap = Pling(scrmap + n);
        Pling(line_updated + n) = 1;
        Pling(line_xtop + n) = 0;
        for (i = 0; i <= xmax; i++) SCREENPUT(thislinemap, i, ' ');
    }
}


void fn1_jumble(int n)
{
    if (n >= 0 && n <= ymax)
    {   int i, thislinemap = Pling(scrmap + n);
        Pling(line_updated + n) = 1;
        Pling(line_xtop + n) = xmax;
        for (i = 0; i <= xmax; i++) SCREENPUT(thislinemap, i, '?');  /* jumbled marker */
    }
}


void fn1_move(int src, int dst)
{
  if (dst >= 0 && dst <= ymax)
  {   if (src < 0 || src > ymax) fn1_jumble(dst);
  }
  else
  {   int srclinemap = Pling(scrmap + src);
      int dstlinemap = Pling(scrmap + dst);
      int srctop = Pling(line_xtop + src);
      int dsttop = Pling(line_xtop + dst);
      Pling(line_updated + dst) = 1;
      Pling(line_updated + src) = 1;
      Pling(scrmap + src) = dstlinemap;
      Pling(scrmap + dst) = srclinemap;
      Pling(line_xtop + src) = dsttop;
      Pling(line_xtop + dst) = srctop;
  }
}



void initial_scr_hardscroll_hint(int dirn, int top, int bot)
{
    if (Pling(save_scroll + 1) >= 0) 
    {   if (Pling(save_scroll + 0) == 0)
        {   Pling(save_scroll + 0) = dirn;
            Pling(save_scroll + 1) = top;
            Pling(save_scroll + 2) = bot;
        }
        else
        {   if (Pling(save_scroll + 1) == top && Pling(save_scroll + 2) == bot)
                Pling(save_scroll + 0) = Pling(save_scroll + 0) + dirn;
            else Pling(save_scroll + 1) =  - 1;
        }
    }
}


void scr_dolineupdates()
{
    int sy = screen_y_of_file_cur;
    int a;
    int again = 0;
    int bx = Pling(marker_x + 10);
    int b_y = Pling(marker_y + 10);
    int kx = Pling(marker_x + 11);
    int ky = Pling(marker_y + 11);
    invblock = o_highlightblock &&
               ky >= b_y &&
               b_y >= 0 &&
               (!t_split ||
                Pling(marker_alternate + 10) == Pling(marker_alternate + 11)) &&
               ((t_column || b_y == ky) ? kx > bx : 1) &&
               (!(Pling(marker_hidden + 10))) &&
               (!(Pling(marker_hidden + 11)));
    screen_y_of_query_cur =  - 1;

start_again:
    if (again)
    {   text_update_info = text_update_info | 15;
        goto exiting;
    }
    again = 1;
    if ((*sys_keywaiting)()) goto exiting;
    if (Pling(save_scroll + 1) >= 0 && Pling(save_scroll + 0) != 0)
    {   Pling(save_scroll + 0) = 0;
        Pling(save_scroll + 1) = 0;
        Pling(save_scroll + 2) = 0;
    }
    if (Pling(line_updated + sy))
    {   a = scr_doline(sy);
        if (a == 2) goto exiting;
        if (a == 3) goto start_again;
    }
    {
      int i;
      for (i = 1; i <= ymax; i++)
      { if (sy + i <= ymax && Pling(line_updated + (sy + i)))
        {   a = scr_doline(sy + i);
            if (a == 2) goto exiting;
            if (a == 3) goto start_again;
        }
        if (sy - i >= 0 && Pling(line_updated + (sy - i)))
        {   a = scr_doline(sy - i);
            if (a == 2) goto exiting;
            if (a == 3) goto start_again;
        }
      }
    }
    scr_curpos();
    if (highlighted != 0) term_inverse(highlighted = 0);
    if (Pling(marker_y + 12) >= 0 && (!((*sys_keywait)(200))))
    {   int i;
        for (i = 0; i <= ymax; i++)
        if (Pling(type + i) == Pling(marker_y + 12)) Pling(line_updated + i) = 1;
        Pling(marker_y + 12) =  - 1;
        again = 0;
        goto start_again;
    }

exiting:
    if (Pling(marker_y + 12) >= 0)
    {   int i;
        for (i = 0; i <= ymax; i++)
        if (Pling(type + i) == Pling(marker_y + 12)) Pling(line_updated + i) = 1;
    }
    Pling(save_scroll + 0) = 0;
    Pling(save_scroll + 1) = 0;
    Pling(save_scroll + 2) = 0;
    return;
}


void scr_wrch(int c)
{
    LOG("writing %x\n", c);
    if ((c & SCREEN_INVERSE) && highlighted == 0)
        term_inverse(highlighted = 1);
    else if (!(c & SCREEN_INVERSE) && highlighted != 0)
        term_inverse(highlighted = 0);
    term_putchar(c & ~SCREEN_INVERSE);
}


int scr_doline(int n)
{
    int skip =  - (xmax + 5);
    int thislinemap = Pling(scrmap + n);
    int xchk = screen_x_of_file_cur + 4;
    int maxtop;
    alt = Pling(type + n) >= 0 &&
          (n < text_top_scr_line || n > text_bot_scr_line);
    if (xchk > xmax) xchk = xmax;
    if (formline(n)) return 3;
    maxtop = (Pling(line_xtop + n) > lbuf_xtop ? Pling(line_xtop + n) :
                                                 lbuf_xtop);
    maxtop = xmax;
    if (maxtop == xmax && n == ymax) maxtop = xmax - screencornerallowed;
    { int i;
      for (i = 0; i <= (( lbuf_xtop > maxtop ? maxtop : lbuf_xtop )) - 1; i++)
      { if (i == xchk)
        {   if ((*sys_keywaiting)()) return 2;
        }
        SCREENPUT(thislinemap, i, SCREENGET(linmap, i));
        if (skip == 0)
        {   scr_wrch(SCREENGET(linmap, i));
            continue;
        }
        if (0 < skip && skip < 4)
        {   int j = i - skip;
            { int k;
              for (k = j; k <= i; k++)
              scr_wrch(SCREENGET(linmap, k));
            }
        }
        else
        {   term_move(n, i);
            scr_wrch(SCREENGET(linmap, i));
        }
        skip = 0;
      }
    }
    {
      int toclear = Pling(line_xtop + n) - lbuf_xtop;
      if (toclear > 0) term_move(n, lbuf_xtop);
      if (toclear > 0)
      {   int i;
          for (i = 1; i <= toclear; i++) term_putchar(' ');
      }
    }
    if (maxtop != xmax &&
        (n != ymax || screencornerallowed == 0))
    {   int c = SCREENGET(linmap, xmax);
        term_move(n, xmax);
        SCREENPUT(thislinemap, xmax, c);
        scr_wrch(c);
    }
    Pling(line_xtop + n) = lbuf_xtop;
    Pling(line_updated + n) = 0;
    refresh();
    return 1;
}


int formline(int n)
{
    int invmask;
    int usualinvmask;
    int ad = Pling(word_ad + n);
    int bad = Pling(byte_ad + n);
    int src = 0;
    int dst = 0;
    int ty = Pling(type + n);
    int c;
    int fill = ' ';
    int flag = ' ';
    int marker;
    int mid;
    int cm;
    int dcol = (alt ? otherbuf->displaycol :
               (ty >= 0 || ty == -3) ? displaycol :
                                       narrow_screen_offset);
    int highlightfill = (highlight_split &&
                         (ty == -6 || ty == -3)) ? 1 : 0;
    if (ty == fileline) screen_x_of_file_cur = xmax;
    lastmark = 0;
    invmask = ((invblock &&
                !t_column &&
                ty > Pling(marker_y + 10) &&
                ty <= Pling(marker_y + 11) &&
                (!t_split ||
                 alt == Pling(marker_alternate + 10))) ||
               highlightfill) ? SCREEN_INVERSE : 0;
    if (ad == statusbuf && !(t_ruler) && helplevel != 3 && highlight_split)
    {   invmask = SCREEN_INVERSE;
        highlightfill = 1;
    }
    usualinvmask = invmask;
    marker = checkmarks(ty, 0);
    mid = result2;
    while (1)
    {
      {
        invmask = usualinvmask;
        c = GETCELL(ad, (bad + src));
        if (dst > xmax)
        {   src = src - 1;
            flag = ( c != CH_LINE ? '+' : SCREENGET(linmap, (dst - 1)) );
            break;
        }
        if (src == marker)
        {
more:       if (invblock && mid == 10)
            {   invmask = SCREEN_INVERSE;
                usualinvmask = invmask;
            }
            else
            {
              {
                if (invblock && mid == 11)
                {   invmask = 0;
                    usualinvmask = invmask;
                }
                else
                {
                  if (mid == 12) invmask = SCREEN_INVERSE;
                  else
                  {   int i;
                      for (i = 1; i <= GETBYTE((Pling(marker_name + mid)), 0); i++)
                      {
                        dcol = dcol - 1;
                        if (dcol == 0 && ty == fileline && src > filecol && (!(alt)))
                        {   displaycol = displaycol - o_colinc;
                            if (displaycol < 0) displaycol = 0;
                            return 1;
                        }
                        if (dcol <= 0)
                        {   SCREENPUT(linmap, dst, GETBYTE((Pling(marker_name + mid)), i));
                            dst = dst + 1;
                        }
                    }
                  }

                }

              }
            }

            do
            {
              {
                if (dst > xmax) break;
                mid = mid + 1;
                if (mid > 15) break;
                if (mid == 12)
                {
                    mid = 15;
                    if ((( alt ? otherbuf->marker_y : Pling(marker_y + 15) )) != ty) break;
                    if ((( alt ? otherbuf->marker_x : Pling(marker_x + 15) )) == src) goto more;
                }
                else
                {
                    if (Pling(marker_alternate + mid) != alt) continue;
                    if (Pling(marker_hidden + mid)) continue;
                    if (Pling(marker_y + mid) != ty) continue;
                    if (Pling(marker_x + mid) == src) goto more;
                }

              }
            } while (1);
            marker = checkmarks(ty, src + 1);
            mid = result2;
          }
        if (src == filecol && ty == fileline && (!(alt))) { screen_x_of_file_cur = dst;
          screen_y_of_file_cur = n; } ;
        src = src + 1;
        cm = c | invmask;

printit:
        if (c > 31 && c != 127 && !(c & TEXT_SPECIAL))
        {   int width = wcwidth((wchar_t)c);
            if (width < 1) width = 1;   /* combining marks etc: one column */
            dcol = dcol - 1;
            if (dcol == 0 && ty == fileline && src > filecol && (!(alt)))
            {   displaycol = displaycol - o_colinc;
                return 1;
            }
            if (dcol <= 0)
            {   int w;
                SCREENPUT(linmap, dst, cm);
                for (w = 1; w < width; w++) SCREENPUT(linmap, dst + w, SCREEN_CONT);
                dst = dst + width;
            }
            continue;
        }
        if (c == CH_LINE)
        {   flag = ( ty < 0 ? ' ' : '<' );
            break;
        }
        if (c == CH_LINEEND) break;
        if (c == ctrl('I'))
        {   int i, j = 7 - (dst & 7);
            for (i = 0; i <= j; i++)
            {   dcol = dcol - 1;
                if (dcol == 0 &&
                    ty == fileline &&
                    src > filecol &&
                    !alt)
                {   displaycol = displaycol - o_colinc;
                    return 1;
                }
                if (dcol <= 0)
                {   SCREENPUT(linmap, dst, ' ' | invmask);
                    dst = dst + 1;
                }
            }
            continue;
        }
        if (c == CH_BOF)
        {   flag = ':';
            break;
        }
        if (c == CH_EOF)
        {   flag = '.';
            break;
        }
        if (c == CH_INVISHYPHEN) break;
        if (c == CH_SOFTHYPHEN)
        {   c = '-';
            cm = '-' | SCREEN_INVERSE;
            goto printit;
          }
        if (c == CH_SOFTSPACE) {
            c = ' ';
            cm = ' ' | SCREEN_INVERSE;
            goto printit;
          }
        if (c == CH_PAGEBREAK) {
            fill = '-';
            flag = 'P';
            break;
          }
        if (c == 127) {
            c = '~';
            cm = '~' | 128;
            goto printit;
          }
        if (c <= 31) {
            dcol = dcol - 1;
            if (dcol == 0 &&
                ty == fileline &&
                src > filecol &&
                (!(alt)))
              {
                displaycol = displaycol - o_colinc;
                return 1;
              }
            if (dcol <= 0) {
                SCREENPUT(linmap, dst, '^' | invmask);
                dst = dst + 1;
              }
            c = c + 'A' - 1;
            cm = cm + 'A' - 1;
            goto printit;
          }
        goto printit;
      }
    }
    ;
    if (ty == fileline && src < filecol && (!(alt))) {
        displaycol = displaycol + o_colinc;
        return 1;
      }
    if (ty == fileline && dcol > 0 && (!(alt))) {
        displaycol = displaycol - o_colinc;
        if (displaycol < 0) displaycol = 0;
        return 1;
      }
    if (ty == ( - 6)) {
        fill = '-';
        flag = 'S' | usualinvmask;
      }
    if (highlightfill) fill = fill | usualinvmask;
    if (ty == ( - 2) && dst > 0) {
        screen_x_of_query_cur = dst;
        screen_y_of_query_cur = n;
        if (o_highlightcur) {
            SCREENPUT(linmap, dst, fill | SCREEN_INVERSE);
            dst = dst + 1;
          }
        }
    lbuf_xtop = ((dst < xmax && fill == ' ') ? dst : xmax );
    while (dst < lbuf_xtop)
    {
      {
        SCREENPUT(linmap, dst, fill);
        dst = dst + 1;
      }
    }
    ;
    SCREENPUT(linmap, dst, fill);
    SCREENPUT(linmap, xmax, flag | usualinvmask);
    if (o_highlightcur && ty == fileline && !(alt))
    {   int c = SCREENGET(linmap, screen_x_of_file_cur);
        SCREENPUT(linmap, screen_x_of_file_cur, c ^ SCREEN_INVERSE);
    }
    if (screen_x_of_file_cur >= lbuf_xtop && screen_y_of_file_cur == n)
        lbuf_xtop = screen_x_of_file_cur + 1;
#if 0
#ifdef DEBUG
{   int k;
    char *l = (char *)(linmap*4);
    LOG("%.2d: \"", n);
    for (k=0; k<lbuf_xtop; k++)
    {   int c = l[k];
        if (c >= 0x80)
        {   LOG("|");
            c &= 0x7f;
        }
        if (c < 0x20)
        {   LOG("^");
            c += '@';
        }
        LOG("%c", c);
    }
    LOG("\"\n");
}
#endif
#endif
    return 0;
}


int hexch(int c)
{
  return ("0123456789ABCDEF")[c & 15];
}


int checkmarks(int n, int src)
{
  {
    int savei = 9999;
    if (n >= 0 && showmarkers) {
        {
          int i;
          for (i = 0; i <= 12; i++)
          {
            if (Pling(marker_hidden + i)) continue;
            if (Pling(marker_alternate + i) != alt) continue;
            if (n == Pling(marker_y + i) && src <= Pling(marker_x + i) && (savei == 9999 || Pling(marker_x + i) < Pling(marker_x + savei))) savei = i;
            }
        }
        {
          int y15;
          int x15;
          y15 = ( alt ? otherbuf->marker_y : Pling(marker_y + 15) );
          x15 = ( alt ? otherbuf->marker_x : Pling(marker_x + 15) );
          if (n == y15 && src <= x15 && (savei == 9999 || x15 < Pling(marker_x + savei))) savei = 15;
          }
        if (t_column &&
           !(Pling(marker_hidden + 10)) &&
           !(Pling(marker_hidden + 11)) &&
           Pling(marker_x + 10) <
              Pling(marker_x + 11) &&
           Pling(marker_y + 10) <
              Pling(marker_y + 11) &&
           n >= Pling(marker_y + 10) &&
           n <= Pling(marker_y + 11) &&
           Pling(marker_y + 10) >= 0 &&
           ((!(t_split)) ||
             (Pling(marker_alternate + 10) == alt &&
              Pling(marker_alternate + 11) == alt)))
            {
            if (src <= Pling(marker_x + 10) && (savei == 9999 || Pling(marker_x + savei) > Pling(marker_x + 10))) savei = 10;
            if (src <= Pling(marker_x + 11) && (savei == 9999 || Pling(marker_x + savei) > Pling(marker_x + 11))) savei = 11;
            }
        if (savei == 9999) return  - 1;
        result2 = savei;
        lastmark = savei + 1;
        return (( (savei == 15 && alt) ? otherbuf->marker_x :
                                         Pling(marker_x + savei) ));
      }
    return  - 1;
  }
}


void scr_curpos()
{
  if (screen_y_of_query_cur >= 0)
    term_move(screen_y_of_query_cur, screen_x_of_query_cur);
  else
    term_move(screen_y_of_file_cur, screen_x_of_file_cur);

}


void escape_menu()
{
  {
    cmd_simple0(0, C("Press \'=\' to define a keyboard macro\n"));
    cmd_simple0(0, C("Or a digit (n) to obey the current content of macro n\n"));
    cmd_simple0(0, C("Or space bar to return to main menu\n"));
    cmd_simple0(0, C("--------------------------------------------\n"));
  }
}


int form_escapecode(int c)
{
 if (c != ESCAPE) {   return c;}
 else
 {
{{
    int c;
    c = ( (*sys_keywait)(30) ? (*sys_rdch)() :
            popupmenu(C("Escape (keyboard macro)...\n"),
                      C("Escape (keyboard macro)...            (or press ? for explanation)\n"),
                      C("Defining and using keyboard macros:\n"),
                      escape_menu) );
    while (c == ESCAPE)
    {
      c = (*sys_rdch)();
    }
    ;
    if (c == '^') {
        (*sys_keywait)(30);
        if ((*sys_keywaiting)()) c = 128 || (*sys_rdch)();
        }
    if (c == '[') {
        (*sys_keywait)(30);
        if ((*sys_keywaiting)()) c = 256 || (*sys_rdch)();
        }
    if (c == 'O') {
        (*sys_keywait)(30);
        if ((*sys_keywaiting)()) c = 512 || (*sys_rdch)();
        }
    if (c >= 'a' && c <= 'z') return 128 + c;
    switch(c)
    {

case 0x200 + 'p':  
case 0x80 + 'a':  
case '0':    return 0x80;

case 0x200 + 'q':  
case 0x200 + 'P':  
case 0x80 + 'b':  
case '1':    return 0x81;

case 0x200 + 'r':  
case 0x200 + 'Q':  
case 0x80 + 'c':  
case '2':    return 0x82;

case 0x200 + 's':  
case 0x200 + 'R':  
case 0x80 + 'd':  
case '3':  
case '|':    return 0x83;

case 0x200 + 't':  
case 0x200 + 'S':  
case 0x80 + 'e':  
case '4':  
case '}':    return 0x84;

case 0x200 + 'u':  
case 0x80 + 'f':  
case '5':    return 0x85;

case 0x200 + 'v':  
case 0x80 + 'g':  
case '6':    return 0x86;

case 0x200 + 'w':  
case 0x80 + 'h':  
case '7':    return 0x87;

case 0x200 + 'x':  
case 0x80 + 'i':  
case '8':    return 0x88;

case 0x200 + 'y':  
case 0x80 + 'j':  
case '9':    return 0x89;

case 0x200 + 'M':  
case 'J':    return ESCAPE;

case 'H':    return 0x80 + 'H';

case ',':    return c | 0x80;

case 0x80 + ')':    return ctrl('Y');

case 0x80 + '.':    return c;

case 0x80 + '-':    return c;

case 0x80 + '(':    return c;

case 0x80 + '6':    return c;

case ';':    return c + 0x80;

case 0x80 + '$':    return c;

case 0x100 + 'A':  
case 'A':    return ctrl('E');

case 0x100 + 'B':  
case 'B':  
case '@':    return ctrl('X');

case 0x100 + 'D':  
case 'D':    return ctrl('S');

case 0x100 + 'C':  
case 'C':    return ctrl('D');

case '-':  
case '=':    return '=' | 0x80;

case ' ':    return ' ' | 0x80;

default:    if ('a' <= c && c <= 'z') return 0x80 | c;
      if ('A' <= c && c <= 'Z') return 0x80 | (c + ('a' - 'A'));
      return 255;
    };
  }
}};
}


int _array1 = 0;

void edit_obey_escapecode(int c)
{
  {
    c = c & 0x7F;
    if (c < 10 || ('a' <= c && c <= 'z'))
    {
      {
        int ad = Pling(pf_keys + (( c < 10 ? c : (c + (10 - 'a')) )));
        int ptr = 0;
        if (ad == 0)
        {
          {
            message0(C("  Escape sequence not defined - ignored\n"));
            (*sys_keywait)(180);
          }
        }
        else
        {
          {
            while (GETBYTE(ad, ptr) != CH_LINE)
            {
              ptr = ptr + 1;
            }
            ;
            meta_chars(ad, 0, ptr, 0);
          }
        }

      }
    }
    else
    {
      switch(c)
      {

case ' ':    break;

default:    message0(C("  Illegal escape sequence - ignored\n"));
        (*sys_keywait)(150);
        break;

case ',':    if (t_column) meta_string(C("^KN"), '^');
        meta_string(C("^QS^KB^X^KK"), '^');
        break;

case 'H':    meta_string(C("^QE^QS"), '^');
        break;

case '.':    meta_string(C("^QS^N"), '^');
        break;

case '-':    meta_string((( t_insertmode ? C(" ^S") : C("^V ^S^V") )), '^');
        break;

case '(':    meta_string(C("^G"), '^');
        break;

case '6':    meta_string(C("^F"), '^');
        break;

case ';':    meta_string(C("^]"), '^');
        break;

case '$':    meta_string(C("^QY"), '^');
        break;

case '=':    {
          int v = singleton(_array1, 31);
          int inbuf = getvec((pf_keys_len + 30) / 4);
          int hat = 0;
          cmd_init(v);
          scr_updateline(0, C("Program which macro key (0 - 9 or a - z):\n"), 1, ( - 2));
          scr_dolineupdates();
          do
          {
            {
              c = (*sys_rdch)();
              if (c == ESCAPE) continue;
              if (c == '^') {
                  hat = 1;
                  continue;
                }
              break;
            }
          } while (1);
          if (c == '|') c = '3';
          if (c == '}') c = '4';
          if (c >= 'a' && c <= 'j' && hat) c = c + '0' - 'a';
          if ('0' <= c && c <= '9')
          {
            c = c - '0';
          }
          else
          {
            if ('a' <= c && c <= 'z')
            {
              c = c + (10 - 'a');
            }
            else
            {
              if ('A' <= c && c <= 'Z')
              {
                c = c + (10 - 'A');
              }
              else
              {
                c = 999;
              }

            }

          }

          if (0 <= c && c <= pf_keys_upb)
          {
            {
              int dispch = c + (( c < 10 ? '0' : 'a' - 10 ));
              statusline1(C("Programming macro key %c:\n"), dispch);
              cmd_simple0(3, C("Enter the string that you want in the macro.\n"));
              cmd_simple1(2, C("The string can be retrieved by typing ESC-%c\n"), dispch);
              cmd_simple0(2, C("Precede control chars with ^P to enter them in the string.\n"));
              if (Pling(pf_keys + c) == 0) Pling(pf_keys + c) = getvec(pf_keys_len / 4 + 2);
              cmd_query(inbuf, pf_keys_len + 22, Pling(pf_keys + c), C("MACRO KEY CONTENT? "), 3);
            }
          }
          else
          {
            {
              message0(C("  Command cancelled\n"));
              (*sys_keywait)(150);
            }
          }

          cmd_finish();
          freevec(inbuf);
        }
      };
    }

  }
}


void replacement(int a, int b, int c)
{
  return;
}


void find(int ty)
{
    int repeat_backward_search = 0;
    int repeat_search = 0;
    int v = getvec(60);
    int answ;
    int found = 0;
    int intcnt = 0;
    int inbuf1 = getvec(80 / 4);
    int inbuf2 = getvec(80 / 4);
    int inbuf3 = getvec(80 / 4);
    int inbuf4 = getvec(80 / 4);
    int fstr = getvec(80 / 4);
    int flen = 0;
    if (fstr == 0) {
        error0(C("System Space Error!!!"));
        goto inter;
      }
    if (ty == 3)
    {   repeat_search = 1;
        if (find_lastop != 1 && find_lastop != 2) {
            error0(C("^L with no previous Find(^QF) or Replace(^QA) commmand to repeat"));
            goto inter;
          }
        ty = find_lastop;
    }
    else
    {
      {
        cmd_init(v);
        if (ty == 1) {
            cmd_simple0(3, C("This command will find a given string.\n"));
            cmd_simple0(3, C("Simply enter the string and press return twice\n"));
            cmd_simple0(3, C("For more info use ^JF (the HELP command about the Find instruction).\n"));
          }
        answ = cmd_query(inbuf1, 78, qbuf_find, C("Find? "), 3);
        if (answ == ctrl('U')) goto inter1;
        if (answ == ESCAPE)
        {   if (ty == 2) PUTBYTE(qbuf_repl, 0, CH_LINE);
            PUTBYTE(qbuf_opt, 0, CH_LINE);
        }
        else
        {
          {
            if (ty == 2) {
                answ = cmd_query(inbuf2, 78, qbuf_repl, C("Replace with? "), 3);
                if (answ == ctrl('U')) goto inter1;
                }
            if (answ == ESCAPE)
              PUTBYTE(qbuf_opt, 0, CH_LINE);
            else
            {
                answ = cmd_query(inbuf3, 78,
                                 qbuf_opt,
                                 C("Options (? for info)? "), 3);
                if (GETBYTE(qbuf_opt, 0) == '?') {
                    if (ty == 2)
                    {   cmd_simple0(0, C("number - find and replace n times\n"));
                        cmd_simple0(0, C("G      - global - replace all, from beginning of file\n"));
                        cmd_simple0(0, C("N      - automatic replace, without asking\n"));
                    }
                    else
                        cmd_simple0(0, C("number - find Nth occurence of string\n"));

                    cmd_simple0(0, C("B      - search backwards\n"));
                    cmd_simple0(0, C("U      - ignore upper/lower case differences\n"));
                    cmd_simple0(0, C("W      - find whole words only\n"));
                    cmd_simple0(0, C("       ^JF for details of wild cards, newlines etc. in search strings\n"));
                    answ = cmd_query(inbuf4, 78, qbuf_opt, C("Options? "), 3);
                  }
                if (answ == ctrl('U')) goto inter1;
            }

          }
        }

        cmd_finish();
      }
    }

    find_lastop = ty;
    {
      int opt_rpt = 1;
      int opt_g = 0;
      int opt_n = 0;
      int opt_b = 0;
      int opt_u = 0;
      int opt_w = 0;
      int i = 0;
      do
      {
        {
          int c = GETBYTE(qbuf_opt, i);
          i = i + 1;
          switch(c)
          {

default:    error1(C("Illegal item \'%c\' in option string - command ignored"), c);
            goto inter;

case 'G':  
case 'g':    opt_g = 1;
            continue;

case 'N':  
case 'n':    opt_n = 1;
            continue;

case 'B':  
case 'b':    {
              opt_b = 1;
              repeat_backward_search = repeat_search;
              continue;
            }

case 'U':  
case 'u':    opt_u = 1;
            continue;

case 'W':  
case 'w':    opt_w = 1;
            continue;

case CH_LINE:    break;   /* BEWARE that this break must exit the loop */

case '0':  
case '1':  
case '2':  
case '3':  
case '4':  
case '5':  
case '6':  
case '7':  
case '8':  
case '9':  
              opt_rpt = c - '0';
    l:        c = GETBYTE(qbuf_opt, i);
              if (c >= '0' && c <= '9')
              {   if (opt_rpt > 3276)
                    opt_rpt = ((1u << (((8) * (4)) - 1)) - 1);
                  else
                    opt_rpt = opt_rpt * 10 + c - '0';
                  i = i + 1;
                  goto l;
              }
              continue;
          }
        }
        break;
      } while (1);
      if ((opt_g || opt_n) && ty != 2)
      {   error0(C("G and N options meaningless without \'replace\' - command cancelled"));
          goto inter;
      }
      if ((opt_g && opt_b))
      {   error0(C("G and B options cannot be used together - command cancelled"));
          goto inter;
      }
      if (opt_w)
      {   PUTBYTE(fstr, 0, ctrl('S'));
          flen = 1;
      }
      { int fptr = 0;
        do
        {   int c = GETBYTE(qbuf_find, fptr);
            if (c == CH_LINE) break;
            if (c == ctrl('N')) c = CH_LINE;
            if (c == ctrl('O'))
            {   fptr = fptr + 1;
                c = GETBYTE(qbuf_find, fptr);
                if (c == CH_LINE) break;
                else c = c | 128;
            }
            if (opt_u && c >= 'a' && c <= 'z') c = (c - 'a') + 'A';
            PUTBYTE(fstr, flen, c);
            flen = flen + 1;
            fptr = fptr + 1;
        } while (1);
      }
      Pling(marker_x + 13) = filecol;
      Pling(marker_y + 13) = fileline;
      Pling(marker_alternate + 13) = 0;
      if (opt_w)
      {   PUTBYTE(fstr, flen, ctrl('S'));
          flen = flen + 1;
          cur_left();
      }
      if (opt_g && cur_moveto(0, 0, C("  Moving to top of text\n"))) goto inter;
      if (repeat_backward_search)
      {   int i;
          for (i = 1; i <= (( opt_w ? flen : flen + 1 )); i++)
          cur_left();
      }

next_find_occurence:
      if (opt_rpt <= 0 && !opt_g) goto no_more_match;
      message0(C("  Searching ...\n"));

next_ch_loop:    {
        int offs = textcur + filecol;
        int ch;
        int chpat;
        int fptr = (fileline == 0 && opt_w && filecol == 0) ? 1 : 0 ;
        int firstc = TEXTGET(textspace, offs);
        intcnt = intcnt + 1;
        if (intcnt == 400) {
            (*sys_keywaiting)();
            if (checkint()) goto inter;
            intcnt = 0;
          }

match_ch_loop:
        if (fptr >= flen) goto match_found;
        chpat = GETBYTE(fstr, fptr);
        ch = TEXTGET(textspace, offs);
        if (ch == chpat ||
            chpat == ctrl('A') ||
            (chpat == ctrl('S') &&
             (ch < '0' || ch > '9') &&
             (ch < 'A' || ch > 'Z') &&
             (ch < 'a' || ch > 'z')) ||
            (chpat > 127 && ch != (chpat & 127)) ||
            (opt_u &&
             ch >= 'a' &&
             ch <= 'z' &&
             (ch + ('A' - 'a') == chpat)))
        {   offs = offs + 1;
            fptr = fptr + 1;
            goto match_ch_loop;
        }
        else
        {   if (opt_b)
            {   if (fileline == 0 && filecol == 0)
                {   if (!found)
                       message0 (C("  String not found\n"));
                    (*sys_keywait)(350);
                    goto no_more_match;
                }
                cur_left();
            }
            else
            {   if (firstc == CH_EOF) goto not_found;
                if (firstc == CH_LINE || firstc >= CH_LINEEND)
                {   filecol = 0;
                    cur_down();
                }
                else filecol = filecol + 1;
            }
            goto next_ch_loop;
        }

      }

not_found:
      if (!(found))
      {   message0(C("  String not found\n"));
          (*sys_keywait)(350);
      }
      goto no_more_match;

match_found:
      found = 1;
      { int i;
        for (i = 1; i <= flen; i++)
        cur_right();
      }
      if (opt_w)
      {   cur_left();
          if (fileline == 0 && filecol < flen) cur_left();
      }
      (*sys_keywaiting)();
      if (checkint()) goto inter;
      if (ty == 2)
      {   int c = 'Y';
          if (!opt_n)
          {   text_update();
              do
              {   scr_updateline(0, C("  Update (Y/N):\n"), 1, ( - 1));
                  scr_dolineupdates();
                  while (text_update_info != 0 && (!((*sys_keywaiting)())))
                  {   text_update();
                      scr_dolineupdates();
                  }
                  if ((*sys_keywait)(100)) break;
                  scr_updateline(0, C("  Update (Y/N):\n"), 1, ( - 2));
                  scr_dolineupdates();
                  if ((*sys_keywait)(100)) break;
              } while (1);
              c = (*sys_rdch)();
          }
          if (c == ctrl('U')) goto no_more_match;
          if (c == 'Y' || c == 'y' || c == ctrl('Y'))
          {   int j = 0;
              int obeyvec = getvec(100 / 4);
              textpush(0);
              { int i;
                for (i = 1; i <= (( opt_w ? flen - 2 : flen )); i++)
                { cur_left();
                  cur_delchar();
                }
              }
              textpush(0);
              do
              {   c = GETBYTE(qbuf_repl, j);
                  if (c == CH_LINE) break;
                  PUTBYTE(obeyvec, j, c);
                  if (c == ctrl('N')) PUTBYTE(obeyvec, j, ctrl('M'));
                  j = j + 1;
              } while (1);
              { int repl = t_insertmode;
                meta_save *lev;
                three_args *savescr = scr_hardscroll_hint;
                scr_hardscroll_hint = replacement;
                t_insertmode = 1;
                meta_chars(obeyvec, 0, j, 0);
                lev = sys_inlevel();
                while ((*sys_keywaiting)() && lev == sys_inlevel())
                  edit_obey_main((*sys_rdch)());
                scr_hardscroll_hint = savescr;
                t_insertmode = repl;
              }
              freevec(obeyvec);
          }
      }
      opt_rpt = opt_rpt - 1;
      goto next_find_occurence;
    }

inter1:
    cmd_finish();

no_more_match:
inter:
    freevec(inbuf1);
    freevec(inbuf2);
    freevec(inbuf3);
    freevec(inbuf4);
    freevec(v);
    freevec(fstr);
}


void edit_obey_help()
{
    int c = popupmenu((( helplevel == 3 ?
       C("^J - enter 'help' request  (or wait for menu to appear)\n") :
          C("^J - enter 'help' request\n") )),
       C("^J - enter 'help' request             (or press ? for list of subjects)\n"),
       C("These are the subjects on which help is available:\n"),
       help_menu);
    if (('a' <= c && c <= 'z') || ('A' <= c && c <= 'Z')) c = ctrl(c);
    switch(c)
    {

case ' ':
      break;

case ':':
case '*':
      if (processbufallowed) help_processbuf();
      break;

case '^':
      if (splitallowed) help_split();
      break;

case ctrl('P'):
      help_ctl();
      break;

case ctrl('B'):
case ctrl('K'):
      help_block();
      break;

case ctrl('H'):
      (*sys_keywait)(120);
      request_helplevel();
      break;

case ctrl('I'):
case ctrl('T'):
      help_tabs();
      break;

case ctrl('L'):
      wspl(2);
      break;

case ctrl('F'):
case ctrl('A'):
      help_find();
      break;

case '0':
case '1':
case '2':
case '3':
case '4':
case '5':
case '6':
case '7':
case '8':
case '9':
      help_markers();
      break;

case ctrl('R'):
      help_ruler();
      break;

default:
      message0(C("  No help is available on that topic\n"));
      (*sys_keywait)(350);
    }
}


void help_menu()
{
  {
    cmd_simple0(0, C("-----------------------------H E L P-------------------------------------------\n"));
    cmd_simple0(0, C("H    -  set help level          P     -  control characters in text\n"));
    cmd_simple0(0, C("T    -  the tab key             0-9   -  place markers\n"));
    cmd_simple0(0, C("F, A -  Find and Replace        B, K  -  block operations\n"));
    cmd_simple1(0, C("R    -  the Ruler line%s\n"), (( splitallowed ? C("          ^     -  split screen") : C("") )));
    if (processbufallowed) cmd_simple0(0, C("*    -  Process Buffers\n"));
    if (wspl_status != 1) cmd_simple0(0, C("L    -  Lisp system and programmed complex edits\n"));
    cmd_simple0(2, C("Press one of the above keys for information on that subject,\n"));
    cmd_simple0(2, C("or press space to continue editing your file.\n"));
    cmd_simple0(0, C("-------------------------------------------------------------------------------\n"));
  }
}


void help_ctl()
{
  {
    int v = getvec(100);
    cmd_init(v);
    cmd_simple0(0, C("Control characters (ASCII values 0-31) may appear in your text. A control\n"));
    cmd_simple0(0, C("character is displayed on the screen as ^ followed by the character itself.\n"));
    cmd_simple0(0, C("However the editor thinks of it as a single character and it is edited,\n"));
    cmd_simple0(0, C("moved over and deleted as such.\n"));
    cmd_simple0(0, C("  As most control characters are commmands to the editor, in order to\n"));
    cmd_simple0(0, C("enter one into the text it must be preceeded with control-p (^P).\n"));
    cmd_simple0(0, C("^J is the character used to represent a newline.\n"));
    cmd_simple0(0, C("^I is a tab, and displays as enough spaces to reach the next tabstop.\n"));
    cmd_simple0(0, C("Characters with ASCII values greater than 127 may not occur in the\n"));
    cmd_simple0(0, C("edited text.\n"));
    cmd_simple0(0, C("The escape character appears in the text as ^[. It may be entered into\n"));
    cmd_simple0(0, C("the text by typing ^P-escape.\n"));
    cmd_simple0(0, C("\n"));
    cmd_simple0(0, C("Control characters and tab characters sometimes cause confusion because they\n"));
    cmd_simple0(0, C("represent a single TEXT position in the file but use more than one SCREEN\n"));
    cmd_simple0(0, C("positions. This editor always edits the TEXT rather than the SCREEN, which\n"));
    cmd_simple0(0, C("sometimes leads to results that are logical but unexpected.\n"));
    cmd_simple0(0, C("The simplest rule is to avoid having control characters in your text.\n"));
    cmd_simple0(0, C("------------------------------------------------------------(press any key)-----\n"));
    message0(C("CONTROL CHARACTERS:\n"));
    (*sys_rdch)();
    cmd_finish();
    freevec(v);
  }
}


void help_block()
{
  {
    int v = getvec(100);
    cmd_init(v);
    cmd_simple0(0, C("<B> and <K> are place markers in the text.\n"));
    cmd_simple0(0, C("They can be set or hidden using ^KB and ^KK, or moved to using ^QB and ^QK.\n"));
    cmd_simple0(0, C("See information on place markers (^J0) for details.\n"));
    cmd_simple0(0, C("The block of text with <B> at the beginning and <K> at the end can be\n"));
    cmd_simple0(0, C("moVed, Copied, Written to a file or deleted(Y).\n"));
    cmd_simple0(0, C("Simply position <B> and <K>, and use ^KV, ^KC, ^KW or ^KY.\n"));
    cmd_simple0(0, C("     ^KB  set the <B> marker (start of block) at the current cursor position\n"));
    cmd_simple0(0, C("     ^KK  set the <K> marker (end   of block) at the current cursor position\n"));
    cmd_simple0(0, C("     ^KV  moVe the block thus marked to where the cursor is now\n"));
    cmd_simple0(0, C("     ^KC  Copy the block thus marked to where the cursor is now\n"));
    cmd_simple0(0, C("     ^KW  copy the block thus marked to a disc file (Write)\n"));
    cmd_simple0(0, C("\n"));
    cmd_simple0(0, C("Usually the block consists of all characters and newlines between <B> and <K>.\n"));
    cmd_simple0(0, C("However if column mode is set (using ^KN), then the block is a\n"));
    cmd_simple0(0, C("rectangular area of text with <B> at top left and <K> at bottom right.\n"));
    cmd_simple0(0, C("This block can also be moVed, Copied, Written or deleted(Y) using the same\n"));
    cmd_simple0(0, C("commands.\n"));
    cmd_simple0(0, C("     ^KN  turn column mode on (or off if it is already on)\n"));
    cmd_simple0(0, C("     ^KH  Hide (or reshow) the block, to improve screen appearance\n"));
    cmd_simple0(0, C("\n"));
    cmd_simple0(0, C("Remember, ^K gives you the complete menu of block commands\n"));
    cmd_simple0(0, C("You are encouraged to experiment.\n"));
    cmd_simple0(0, C("---------------------------------------------------------(press any key)-------\n"));
    message0(C("BLOCK  OPERATIONS:\n"));
    (*sys_rdch)();
    cmd_finish();
    freevec(v);
  }
}


void help_tabs()
{
  {
    int v = getvec(100), c;
    cmd_init(v);
    cmd_simple0(0, C("There are two possible uses for the tab (^I) key, depending on the type of text\n"));
    cmd_simple0(0, C("being edited. Switch between the two states by typing ^OV\n"));
    cmd_simple0(0, C("\n"));
    cmd_simple0(0, C("VARI-TABS:\n"));
    cmd_simple0(0, C("If the tab key is pressed in variable tab mode, the cursor will be advanced to\n"));
    cmd_simple0(0, C("the next tabstop, or onto the first of the next line if there are no more.\n"));
    cmd_simple0(0, C("The tabstops currently set are displayed as '!'s in the Ruler line.\n"));
    cmd_simple0(0, C("The exact action depends on whether INSERT MODE is on (^V).\n"));
    cmd_simple0(0, C("\n"));
    cmd_simple0(0, C("PROGRAM INDENTATION:\n"));
    cmd_simple0(0, C("If the tab key is pressed in program indent mode, a newline will be inserted\n"));
    cmd_simple0(0, C("and the cursor will advance by the same indentation as the line above.\n"));
    cmd_simple0(0, C("This is very useful when editing the source of programs written in a\n"));
    cmd_simple0(0, C("structured language.\n"));
    cmd_simple0(0, C("\n"));
    cmd_simple1(0, C("At the moment the editor is in %s mode.\n"), (( t_varitabs ? C("VARI-TABS") : C("PROGRAM INDENTATION") )));
    cmd_simple0(0, C("\n"));
    cmd_simple0(0, C("Note that neither of these puts literal 'tab' characters into your text,\n"));
    cmd_simple0(0, C("only spaces.\n"));
    cmd_simple0(0, C("   press ^QI   for a VARI-TAB, regardless of current mode.\n"));
    cmd_simple0(0, C("   press ^KI   ('blocK'-structured tab) for a PROGAM INDENTATION tab,\n"));
    cmd_simple0(0, C("                              regardless of current mode.\n"));
    cmd_simple0(0, C("-----------------------------------------------------------(press any key)-------\n"));
    (*sys_keywait)(120);
    message0(C("TABS:\n"));
    c = (*sys_rdch)();
    if (c == '1') t_varitabs = 0;
    if (c == '2' || c == '3') t_varitabs = 1;
    if (c == 'R' || c == 'r' || c == ctrl('R')) t_ruler = !(t_ruler);
    if (c == 'W' || c == 'w' || c == ctrl('W')) t_wordwrap = !(t_wordwrap);
    cmd_finish();
    freevec(v);
  }
}


void help_find()
{
  {
    int v = getvec(100);
    cmd_init(v);
    cmd_simple0(0, C("To find a string in the text, type ^QF, then the string that you wish to find,\n"));
    cmd_simple0(0, C("then two carriage returns. This will find the next occurence of the string\n"));
    cmd_simple0(0, C("after the cursor. The second carriage return means 'default options'.\n"));
    cmd_simple0(0, C("  In the find string the following characters have special meanings:\n"));
    cmd_simple0(0, C("    ^A    Matches any character\n"));
    cmd_simple0(0, C("    ^S    Matches any non-alphanumeric character\n"));
    cmd_simple0(0, C("    ^N    Matches a newline in the text\n"));
    cmd_simple0(0, C("    ^Oc   for a given character c, matches any character EXCEPT c\n"));
    cmd_simple0(0, C("To place these or any other control characters in the find string,\n"));
    cmd_simple0(0, C("precede it with ^P - otherwise it is a command to the editor.\n"));
    cmd_simple0(0, C("To any question, use ^H to restore the previous entry.\n"));
    cmd_simple0(0, C("  ^QA (find And replace) will also prompt for a replacement string.\n"));
    cmd_simple0(0, C("The find string will be located and the editor will ask if you want the\n"));
    cmd_simple0(0, C("replacement to occur.\n"));
    cmd_simple0(0, C("  Both commands also prompt for options - try using the command for details.\n"));
    cmd_simple0(0, C("  ^L will repeat the previous find or replace operation.\n"));
    cmd_simple0(0, C("  ^QV will move the cursor to its position before the last find or replace.\n"));
    cmd_simple0(0, C("    This can be useful if you mistype the find string.\n"));
    cmd_simple0(0, C("  ^U will interrupt a search at any time.\n"));
    cmd_simple0(0, C("-----------------------------------------------------------(press any key)-------\n"));
    message0(C("\'FIND\'  and  \'FIND AND REPLACE\':\n"));
    (*sys_rdch)();
    cmd_finish();
    freevec(v);
  }
}


void help_markers()
{
  {
    int v = getvec(100);
    cmd_init(v);
    cmd_simple0(0, C("There are 12 place markers, Which are useful for moving quickly to a position\n"));
    cmd_simple0(0, C("in the text that has already been visited.\n"));
    cmd_simple0(0, C("^Kn (for any digit n), ^KB and ^KK will drop the marker at the current\n"));
    cmd_simple0(0, C("    cursor postion. If the marker is already set at that postion it will\n"));
    cmd_simple0(0, C("    be hidden, but its position still remembered.\n"));
    cmd_simple0(0, C("^Qn , ^QB and ^QK will move the cursor to the given marker,\n"));
    cmd_simple0(0, C("    and make it visible if it was hidden.\n"));
    cmd_simple0(0, C("^KH Hides the <B> and <K> markers, or reveals them if they were hidden.\n"));
    cmd_simple0(0, C("\n"));
    cmd_simple0(0, C("the <B> and <K> markers have special uses in doing BlocK operations -\n"));
    cmd_simple0(0, C("try ^JK for more information on these.\n"));
    cmd_simple0(0, C("\n"));
    cmd_simple0(0, C("You are encouraged to experiment.\n"));
    cmd_simple0(0, C("------------------------------------------------------------(press any key)--------\n"));
    message0(C("PLACE  MARKERS,  <0> ... <9>, <B> and <K>:\n"));
    (*sys_rdch)();
    cmd_finish();
    freevec(v);
  }
}


void help_ruler()
{
  {
    int v = getvec(100);
    cmd_init(v);
    cmd_simple0(0, C("The ruler line displays the currently set tabstops and the left and right\n"));
    cmd_simple1(0, C("margin settings, and whether 'PROGRAM INDENT' tab mode is on%s.\n"), (( t_varitabs ? C("") : C(" (as it is now)") )));
    cmd_simple0(0, C("   >  in the left hand margin - PROGRAM INDENT tab mode is ON\n"));
    cmd_simple0(0, C("   L  the Left margin\n"));
    cmd_simple0(0, C("   R  the Right margin\n"));
    cmd_simple0(0, C("   -  characters between L and R\n"));
    cmd_simple0(0, C("   !  active tabstops (ie between L and R)\n"));
    cmd_simple0(0, C("Tabstops are initially set every 8 characters.\n"));
    cmd_simple0(0, C("Most commands concerned with tabs are on the ^O (Onscreen) menu,\n"));
    cmd_simple0(0, C("examine this for commands to set and clear tabstops and margins.\n"));
    cmd_simple0(0, C("Variable tabs (see ^JT) and column block operations (see ^JB) are very useful\n"));
    cmd_simple0(0, C("for preparing text organised in columns or tables.\n"));
    cmd_simple0(0, C("    ^OV   switch between VARI-TABS and PROGRAM INDENT modes.\n"));
    cmd_simple0(0, C("\n"));
    cmd_simple0(0, C("The right margin R affects where wordwrap (^OW) occurs on the line\n"));
    cmd_simple0(0, C("and paragraph reform (^B). The left margin affects the RETURN key\n"));
    cmd_simple0(0, C("and wordwrap and paragraph reform. The can be set via ^OR and ^OL\n"));
    cmd_simple0(0, C("Their operation can be suspended via ^OX (margin release on/off).\n"));
    cmd_simple0(0, C("------------------------------------------------------------(press any key)--------\n"));
    message0(C("THE RULER LINE  L-------!-------!-------!-------!----R:\n"));
    (*sys_rdch)();
    cmd_finish();
    freevec(v);
  }
}

int cmd_savevec = 0;
int cmd_saveptr = 0;
int cmd_curline = 0;

void wsmain(int defaultinit, int otherinit, int initstring)
{
    int vv = getvec(5 * ((17) + 1));
    int stat1 = getvec(80 / 4);
    int stat2 = getvec(80 / 4);
    int stat3 = getvec(80 / 4);
    int stat4 = getvec(80 / 4);
    int prevruler;
    int prevhelp =  - 1;
    int oldtop;
    int oldbot;
    int oldsplit;
    int oldttvl = 0;
    int oldupper = 1;
    LOG("vv = %d\n", vv);
    marker_x = vv;
    marker_y = (vv + (17)) * 1;
    marker_hidden = (vv + 2 * (17)) * 1;
    marker_name = (vv + 3 * (17)) * 1;
    marker_alternate = (vv + 4 * (17)) * 1;
    Pling(marker_name + 0) = C("<0>");
    Pling(marker_name + 1) = C("<1>");
    Pling(marker_name + 2) = C("<2>");
    Pling(marker_name + 3) = C("<3>");
    Pling(marker_name + 4) = C("<4>");
    Pling(marker_name + 5) = C("<5>");
    Pling(marker_name + 6) = C("<6>");
    Pling(marker_name + 7) = C("<7>");
    Pling(marker_name + 8) = C("<8>");
    Pling(marker_name + 9) = C("<9>");
    Pling(marker_name + 10) = C("<B>");
    Pling(marker_name + 11) = C("<K>");
    Pling(marker_name + 15) = C(" ... ");
    {
      int i;
      for (i = 0; i <= (17) - 1; i++)
      {
        Pling(marker_y + i) =  - 1;
        Pling(marker_hidden + i) = 0;
        Pling(marker_alternate + i) = 0;
      }
    }
    left_margin = 0;
    right_margin = xmax - 5;
    {
      int i;
      for (i = 0; i <= 240; i++)
      PUTBYTE(tabbuf, i, ' ');
    }
    {
      int i;
      for (i = left_margin; i <= right_margin; i = i + 8)
      PUTBYTE(tabbuf, i, '!');
    }
    t_tabindent = 1;
    t_marrel = 0;
    build_tabline();
    line_spacing = 1;
    t_directory = 0;
    t_editing = 1;
    t_column = 0;
    interrupt = 0;
    find_lastop = 0;
    { showctlchars = 1;
    showmarkers = 1; } ;
    {
      int dreadful_fudge = twid;
      initialise_toggles();
      twid = dreadful_fudge;
    }
    prevruler = !(t_ruler);
    cmd_curline = 1;
    pf_keys_upb = 36;
    pf_keys_len = 80;
    pf_keys = getvec(pf_keys_upb + 1);
    {
      int i;
      for (i = 0; i <= pf_keys_upb; i++)
      Pling(pf_keys + i) = 0;
    }
    text_top_scr_line = 10;
    text_bot_scr_line = ymax;
    text_top_vis_line = 0;
    t_split = 0;
    {
      no_args_result *savewait = sys_keywaiting;
      if (defaultinit != 0) {
          if (meta_file(defaultinit, 0) != 0)
            while ((*sys_keywaiting)() && sys_keywaiting != savewait)
            {
              edit_rdch_obey();
            }
            ;
          defaultinit = 0;
        }
      if (otherinit != 0) {
          if (meta_file(otherinit, 1))
            while ((*sys_keywaiting)() && sys_keywaiting != savewait)
            {
              edit_rdch_obey();
            }
            ;
          otherinit = 0;
        }
      if (initstring != 0) {
          meta_string(initstring, '^');
          initstring = 0;
          while ((*sys_keywaiting)() && sys_keywaiting != savewait)
          {
            edit_rdch_obey();
          }
          ;
        }
      }
    while (t_editing)
    {
      {
        interrupt = 0;
        if (text_top_vis_line != oldttvl) {
            text_update_info = text_update_info | 7;
            oldttvl = text_top_vis_line;
          }
        scroll_top_line = (( helplevel == 3 ? 9 : 1 )) + (( t_ruler ? 1 : 0 ));
        scroll_bot_line = ymax;
        ruler_scr_line = scroll_top_line - 1;
        if (t_ruler != prevruler || prevhelp != helplevel) text_update_info = text_update_info | 15;
        prevruler = t_ruler;
        if (prevhelp != helplevel && helplevel == 3) print_main_menu();
        prevhelp = helplevel;
        if (!(t_split))
        {
          {
            int dtop = scroll_top_line - text_top_scr_line;
            oldtop =  - 1;
            oldbot =  - 1;
            oldsplit =  - 1;
            if (dtop != 0 || text_bot_scr_line != scroll_bot_line) {
                text_update_info = text_update_info | 7;
                text_top_scr_line = scroll_top_line;
                text_top_vis_line = text_top_vis_line + dtop;
                text_bot_scr_line = scroll_bot_line;
              }
            }
        }
        else
        {
          {
            if (scr_y_of_split < scroll_top_line + 4) scr_y_of_split = scroll_top_line + 4;
            if (scr_y_of_split > scroll_bot_line - 4) scr_y_of_split = scroll_bot_line - 4;
            set_window_limits();
            if (scroll_top_line != oldtop || scroll_bot_line != oldbot || scr_y_of_split != oldsplit) {
                swapbufs();
                set_window_limits();
                text_update();
                swapbufs();
                oldupper = 1;
                oldtop = scroll_top_line;
                oldbot = scroll_bot_line;
                oldsplit = scr_y_of_split;
              }
            }
        }

        {
          int upp = text_top_scr_line < other_t_t_s_l();
          if (oldupper != upp && t_split) {
              scr_updateline(scr_y_of_split, (( upp ? C("UPPER-Window-Active\n") : C("LOWER-Window-Active\n") )), 1, ( - 6));
              oldupper = upp;
            }
          }
        statusline(C("  EDITING \"%s\"  LINE=%i3  COL=%i2  CHAR=%i4  %s %s\n"), source_filename, lines_rolled_past + fileline + 1, filecol + 1, 1 + (textsp - textstart) + filecol + scb_dst_ptr * blcksize, (( GETBYTE(source_filename, 0) > 14 ? C("") : C("    ") )), (( browse ? C("BROWSE") : ( t_insertmode ? C("INSERT MODE") : C("REPLACE MODE") ) )));
        do
        {
          {
            text_update();
            scr_dolineupdates();
          }
        } while (text_update_info != 0 && (!((*sys_keywaiting)())));
        rptstop = 0;
        {
          int key = (*sys_keywaiting)();
          while (!(key))
          {
            {
              if (processbufallowed && check_processes_for_output()) break;
              key = (*sys_keywait)(10);
            }
          }

          if (key) do
            {
              edit_rdch_obey();
            } while ((*sys_keywaiting)());
          }
      }
    }
    ;
    {
      int i;
      for (i = 0; i <= pf_keys_upb; i++)
      if (Pling(pf_keys + i) != 0) freevec(Pling(pf_keys + i));
      }
    freevec(pf_keys);
    freevec(vv);
    freevec(stat1);
    freevec(stat2);
    freevec(stat3);
    freevec(stat4);
}


void set_window_limits()
{
  if (text_top_scr_line < other_t_t_s_l())
  {
    {
      int dtop = scroll_top_line - text_top_scr_line;
      if (text_bot_scr_line != scr_y_of_split || dtop != 0) text_update_info = text_update_info | 7;
      text_bot_scr_line = scr_y_of_split - 1;
      text_top_scr_line = scroll_top_line;
      text_top_vis_line = text_top_vis_line + dtop;
    }
  }
  else
  {
    {
      int dtop = (scr_y_of_split + 1) - text_top_scr_line;
      if (text_bot_scr_line != scroll_bot_line || dtop != 0) text_update_info = text_update_info | 7;
      text_bot_scr_line = scroll_bot_line;
      text_top_scr_line = scr_y_of_split + 1;
      text_top_vis_line = text_top_vis_line + dtop;
    }
  }

}


int other_t_t_s_l()
{
  return otherbuf->text_top_scr_line;
}


void print_main_menu()
{
  {
    scr_updateline(1, C("-------------------------------M A I N   M E N U--------------------------------\n"), 1, ( - 1));
    scr_updateline(2, C("------Cursor  Movement------|--Delete--|----Miscellaneous-----|---Other Menus---\n"), 1, ( - 1));
    scr_updateline(3, C("          ^E char up        |^G char rt| ^I Tab or indent     | (from Main only)\n"), 1, ( - 1));
    scr_updateline(4, C("  ^A   ^S left ^D right ^F  |^T word rt| ^V Insert On or Off  |^J Help  ^K Block\n"), 1, ( - 1));
    scr_updateline(5, C(" word lf  ^X down    word rt|^Y  line  | ^L Find/Replce again |^Q Quick ^P CtlCh\n"), 1, ( - 1));
    scr_updateline(6, C("---------Scrolling----------|^H  undel | ^] ditto char above  |^KX save and exit\n"), 1, ( - 1));
    scr_updateline(7, C("^W line down  ^R screen down|-Paragrph-| ^N Insert a RETURN   |^KQ cancel edit\n"), 1, ( - 1));
    scr_updateline(8, C("^Z line up    ^C screen up  |^B justify| ^U Stop a command    |^^ split/swap\n"), 1, ( - 1));
  }
}


void edit_rdch_obey()
{
    int c;
    meta_lisp_allowed = 1;
    c = (*sys_rdch)();
    meta_lisp_allowed = 0;
    edit_obey_main(c);
}


meta_save *sys_inlevel()
{
  return meta_savevec;
}


int meta_rdch()
{
    int c;
    meta_len = meta_len - 1;
    if (meta_len < 0) return meta_endstream(8, 0);
    c = GETBYTE(meta_wad, meta_bad);
    meta_bad = meta_bad + 1;
    if (c == meta_ctlprefix) {
        meta_len = meta_len - 1;
        if (meta_len < 0) return meta_endstream(8, 0);
        c = GETBYTE(meta_wad, meta_bad);
        meta_bad = meta_bad + 1;
        if (c == '(')
        {
          if (meta_lisp_allowed) return wspl2(3, 1);
          }
        else
        {
          if (c == '*')
          {
            c = meta_ctlprefix;
          }
          else
          {
            c = ctrl(c);
          }

        }

      }
    return c;
}


int meta_endstream(int endroutine_number, int parm)
{
    meta_save *v = meta_savevec;
    meta_savevec = v->chain;
    meta_ctlprefix = v->ctlprefix;
    meta_len = v->len;
    meta_bad = v->bad;
    meta_wad = v->wad;
    meta_wad_file = v->file;
    sys_keywait = v->keywait;
    sys_keywaiting = v->keywaiting;
    sys_killkbd = v->killkbd;
    sys_rdch = v->rdch;
    free(v);
    switch (endroutine_number)
    {
case 5: return sys_keywait(parm);
case 6: return sys_keywaiting();
case 7: sys_killkbd(); return 0;
case 8: return sys_rdch();
    }
    return EOF;
}


void meta_killkbd(void)
{
  meta_endstream(7, 0);
}


int meta_keywaiting()
{
   if (meta_len != 0) return 1;
   else return meta_endstream(6, 0);
}


int meta_keywait(int time)
{
   if (meta_len != 0) return 1;
   else return meta_endstream(5, time);
}


void meta_chars(int wad, int bad, int len, int ctlprefix)
{
    meta_save *save = (meta_save *)malloc(sizeof(meta_save));
    if (sys_rdch != meta_rdch && sys_rdch != meta_filerdch) meta_savevec = 0;
    setupsave(save);
    meta_savevec = save;
    meta_ctlprefix = ctlprefix;
    meta_len = len;
    meta_bad = bad;
    meta_wad = wad;
    sys_keywait = meta_keywait;
    sys_keywaiting = meta_keywaiting;
    sys_killkbd = meta_killkbd;
    sys_rdch = meta_rdch;
}


void meta_string(int s, int ctlprefix)
{
  meta_chars(s, 1, GETBYTE(s, 0), ctlprefix);
}


int meta_file(int filename, int complain)
{
    FILE *scb = sys_findinput(filename);
    meta_save *save;
    if (scb == NULL) {
        if (complain) error1(C("Cannot find/open file \"%s\""), filename);
        return 0;
      }
    if (sys_rdch != meta_rdch && sys_rdch != meta_filerdch) meta_savevec = 0;
    save = (meta_save *)malloc(sizeof(meta_save));
    setupsave(save);
    meta_savevec = save;
    meta_ctlprefix = '\\';
    meta_len = 0;
    {
      FILE *i = Finput;
      Finput = scb;
      meta_bad = sys_filerdch();
      Finput = i;
    }
    meta_wad_file = scb;
    meta_wad = -1;
    sys_keywait = meta_filekeywait;
    sys_keywaiting = meta_filekeywaiting;
    sys_killkbd = meta_filekillkbd;
    sys_rdch = meta_filerdch;
    return  - 1;
}


int meta_filerdch()
{
    int c;
    FILE *i = Finput;
    Finput = meta_wad_file;

again:    c = metanextc(i);
    if (c == ( - 1)) return meta_endstream(8, 0);
    if (c == ' ' || c == ctrl('I') || c == CH_LINE) goto again;
    if (c == meta_ctlprefix) {
        c = metanextc(i);
        if (c == ( - 1)) return meta_endstream(8, 0);
        if (c == ' ' || c == ctrl('I')) goto done;
        if (c == CH_LINE) {
            c = ctrl('M');
            goto done;
          }
        if (c == '*') {
            c = meta_ctlprefix;
            goto done;
          }
        if (c == '~') {
            c = 0x7F;
            goto done;
          }
        if (c == '=') {
            c = metanextc(i);
            if (c == ( - 1)) return meta_endstream(8, 0);
            meta_ctlprefix = c;
            goto again;
          }
        if (c == ';') {
            while (c != CH_LINE)
            {
              {
                c = metanextc(i);
                if (c == ( - 1)) return meta_endstream(8, 0);
                }
            }
            ;
            goto again;
          }
        if (c == '(') {
            Finput = (FILE *)i;
            return ( meta_lisp_allowed ? wspl2(3, 0) : c );
          }
        c = ctrl(c);
      }

done:
     while (meta_bad == ' ' ||
            meta_bad == ctrl('I') ||
            meta_bad == CH_LINE) meta_bad = sys_filerdch();
    Finput = (FILE *)i;
    return c;
}


int metanextc(FILE *i)
{
    int c;
    c = meta_bad;
    if (c == ( - 1))
    {   fclose(Finput);
        Finput = i;
    }
    else meta_bad = sys_filerdch();
    return c;
}


void meta_filekillkbd(void)
{
    Finput = meta_wad_file;
    fclose(Finput);
    meta_endstream(7, 0);
}


int meta_filekeywaiting()
{
    FILE *i = Finput;
    if (meta_bad != ( - 1)) return 1;
    Finput = meta_wad_file;
    fclose(Finput);
    Finput = i;
    return meta_endstream(6, 0);
}


int meta_filekeywait(int time)
{
    FILE *i = Finput;
    if (meta_bad != ( - 1)) return 1;
    Finput = meta_wad_file;
    fclose(Finput);
    Finput = i;
    return meta_endstream(5, time);
}


void setupsave(meta_save *save)
{
    save->chain = meta_savevec;
    save->ctlprefix = meta_ctlprefix;
    save->len = meta_len;
    save->bad = meta_bad;
    save->wad = meta_wad;
    save->file = meta_wad_file;
    save->keywait = sys_keywait;
    save->keywaiting = sys_keywaiting;
    save->killkbd = sys_killkbd;
    save->rdch = sys_rdch;
}


void edit_obey_main(int c)
{
    int pagelen = ((text_bot_scr_line - text_top_scr_line) * 3) / 4;
    one_arg *cur_op = ( t_insertmode ? cur_inschar : cur_replacechar );
    int is_escape = 0;
    if (c <= 127) { c = form_escapecode(c); is_escape = (c > 127); }
    if (c == narrow_flip_char)
    {
      new_narrow_offset();
    }
    else
    {
      if (is_escape)
      {
        edit_obey_escapecode(c);
      }
      else if (c > 127)
      {
        if (!(t_marrel) && filecol >= right_margin && t_wordwrap && !(browse)) wrap(ins_ch_line, left_margin);
        (*cur_op)(c);
        cur_right();
      }
      else
      {
        switch(c)
        {

case 0:    break;

default:  
l:    if (!(t_marrel) && filecol >= right_margin && t_wordwrap && !(browse)) wrap(ins_ch_line, left_margin);

case ' ':  
          (*cur_op)(c);
          cur_right();
          break;

case '(':    if (t_bracket) text_forw_bra_search();
          if (!browse) goto l;
          break;

case ')':    if (t_bracket) text_back_bra_search();
          if (!(browse)) goto l;
          break;

case ctrl('\\'):  
          {
            int c = TEXTGET(textspace, (textcur + filecol));
            int c2 = ('A' <= c && c <= 'Z') ? c - 'A' + 'a' :
                     ('a' <= c && c <= 'z') ? c - 'a' + 'A' : c;
            if (c != c2) cur_replacechar(c2);
            cur_right();
          }
          break;

case ctrl('_'):    block_endwordleft();
          break;

case ctrl('B'):    paragraph_justify();
          break;

case ctrl('U'):    message0(C("* * * Interrupt - no command in progress\n"));
          (*sys_keywait)(300);
          break;

case ctrl('M'):    if (processbufallowed && twid != 0)
          {
            send_line_to_process(totwid);
          }
          else
          {
            ws_carriage_return(CH_LINE);
          }

          break;

case ctrl('N'):    ins_ch_line(CH_LINE);
          break;

case ctrl('S'):
          if (fileline == 0 && filecol == 0) filetop_message();
          else cur_left();
          break;

case ctrl('D'):    cur_right();
          break;

case ctrl('X'):    cur_vertical(cur_down);
          break;

case ctrl('E'):    if (fileline == 0)
          {
            filetop_message();
          }
          else
          {
            cur_vertical(cur_up);
          }

          break;

case ctrl('Z'):    {
            int prev = fileline;
            cur_down();
            if (prev != fileline) {
                text_top_vis_line = text_top_vis_line + 1;
                (*scr_hardscroll_hint)( - 1, text_top_scr_line + 1, text_bot_scr_line);
              }
            }
          break;

case ctrl('W'):    if (text_top_vis_line == 0)
          {
            filetop_message();
          }
          else
          {
            {
              text_top_vis_line = text_top_vis_line - 1;
              cur_up();
              if (text_top_vis_line >= 0) (*scr_hardscroll_hint)(1, text_top_scr_line, text_bot_scr_line - 1);
              }
          }

          break;

case ctrl('C'):    text_top_vis_line = text_top_vis_line + pagelen;
          {
            int i;
            for (i = 1; i <= pagelen; i++)
            cur_down();
          }
          break;

case ctrl('R'):    if (text_top_vis_line == 0 && fileline < ymax)
          {
            filetop_message();
          }
          else
          {
            {
              text_top_vis_line = text_top_vis_line - pagelen;
              {
                int i;
                for (i = 1; i <= pagelen; i++)
                cur_up();
              }
            }
          }

          break;

case ctrl('A'):    block_wordleft();
          break;

case ctrl('F'):    block_wordright();
          break;

case ctrl('T'):    if (browsemode()) break;
          block_delword();
          break;

case ctrl('G'):    cur_del_check_ch_line((no_args *)cur_delchar_backwards);
          textpush(0);
          break;

case 0x7F:    if (filecol != 0 || fileline != 0)
          {
            {
              int ch = TEXTGET(textspace, (textcur + filecol));
              cur_left();
              if (t_insertmode || ch == CH_LINE || ch >= CH_LINEEND)
              {
                cur_del_check_ch_line((no_args *)cur_delchar);
              }
              else
              {
                {
                  int ch2 = TEXTGET(textspace, (textcur + filecol));
                  if (ch2 != CH_LINE && ch2 < CH_LINEEND) cur_replacechar(' ');
                  }
              }

              textpush(0);
            }
          }
          else
          {
            filetop_message();
          }

          break;

case ctrl('V'):    t_insertmode = !(t_insertmode);
          break;

case ctrl('L'):    find(3);
          break;

case ctrl('Y'):    if (browsemode()) break;
          (*scr_hardscroll_hint)( - 1, text_top_scr_line + (fileline - text_top_vis_line) + 1, text_bot_scr_line);
          text_delline();
          break;

case ctrl('Q'):    edit_obey_quick();
          break;

case ctrl('K'):    edit_obey_block();
          break;

case ctrl('O'):    edit_obey_onscreen();
          break;

case ctrl('P'):    edit_obey_print();
          break;

case ctrl('J'):    edit_obey_help();
          break;

case ctrl('I'):    edit_obey_tab(t_tabindent);
          break;

case ctrl('H'):    if (textpop(1) == CH_LINE) ins_ch_line(0);
          break;

case ctrl(']'):    textditto();
          cur_right();
          break;

case ctrl('['):    scr_jumbled();   /* Is this ESC these days? */
          break;

case ctrl('^'):    edit_obey_swap();
        };
      }

    }
}


void filetop_message()
{
    message0(( lines_rolled_past == 0 ? C("  Top of the file\n") : C("  Start of buffer - cannot rewind (big file)\n") ));
    rptstop = 1;
    (*sys_keywait)(200);
}


void ins_ch_line(int eolchar)
{
    int near_bot = text_bot_scr_line - screen_y_of_file_cur < 3;
    if (eolchar != 0) cur_inschar(eolchar);
    if (near_bot)
    {
        text_top_vis_line = text_top_vis_line + 1;
        (*scr_hardscroll_hint)( - 1, text_top_scr_line + 1, screen_y_of_file_cur);
    }
    else
    {
        (*scr_hardscroll_hint)(1, screen_y_of_file_cur + (( filecol == 0 ? 0 : 1 )), text_bot_scr_line - 1);
    }
}


void cur_del_check_ch_line(no_args *delcharop)
{
    int ch = TEXTGET(textspace, (textcur + filecol));
    (*delcharop)();
    if (ch == CH_LINE) (*scr_hardscroll_hint)( - 1, screen_y_of_file_cur + 1, text_bot_scr_line);
}


void quick_menu()
{
  {
    cmd_simple0(0, C("-----------------------------Q U I C K   M E N U--------------------------------\n"));
    cmd_simple0(0, C("------Cursor  Movement------|--Delete--|----Miscellaneous-----|---Other Menus---\n"));
    cmd_simple0(0, C("           E screen top     |Y line  rt|F Find text in file   | (from Main only)\n"));
    cmd_simple0(0, C("  S line begin   D line end |DEL lin lf|A find And replace    |^J Help  ^K Block\n"));
    cmd_simple0(0, C("           X screen bot     |H   undel |I variable tab        |^Q Quick ^P CtlCh\n"));
    cmd_simple0(0, C("move to:--------------------|----------|Q Repeat command or   |^O Onscreen\n"));
    cmd_simple0(0, C(" R top of text     V last find or block|  key  until  space   |Space bar returns\n"));
    cmd_simple0(0, C(" C bottom of text  L line number       |  bar  or other key   |you to Main Menu.\n"));
    if (helplevel < 3) cmd_simple0(0, C("--------------------------------------------------------------------------------\n"));
    }
}


void menu1()
{
  message0(C("Move to absolute line in text:\n"));
}


void edit_obey_quick()
{
  {
    int c = popupmenu(C("^Q - press a 'quick' command key\n"),
                      C("^Q - press a 'quick' command key      (or press ? for list of commands)\n"),
                      C("^Q - these are the available commands:\n"),
                      quick_menu);
    if (('A' <= c && c <= 'Z') || ('a' <= c && c <= 'z')) c = ctrl(c);
    switch(c)
    {

default:    message0(C("  Not a ^Q command - ignored\n"));
      (*sys_keywait)(450);
      break;

case ' ':    break;

case ctrl('H'):    if (textpop(0) == CH_LINE) ins_ch_line(0);
      break;

case ctrl('I'):    edit_obey_tab(0);
      break;

case ctrl('S'):    
      while (filecol != 0) cur_left();
      break;

case ctrl('D'):    cur_endofline();
      break;

case ctrl('E'):    while (fileline > text_top_vis_line && fileline > 0)
      {
        cur_up();
      }
      ;
      break;

case ctrl('L'):    {
        int answ = cmd_query_numeric(menu1, C("Line number? "));
        int answ2 = result2;
        if (answ == ctrl('U') || GETBYTE(qbuf_line, 0) == CH_LINE) {
            message0(C("  Command ignored\n"));
            (*sys_keywait)(200);
            break;
          }
        message1(C("  Moving to line %N ...\n"), answ2);
        cur_moveto(answ2 - (1 + lines_rolled_past), 0, 0);
        break;
      }

case ctrl('X'):    cur_moveto(text_top_vis_line + (text_bot_scr_line - text_top_scr_line) - 1, 0, C("\n"));
      break;

case ctrl('C'):    cur_moveto(99999999, 9999, C("  Moving to end of text ...\n"));
      break;

case ctrl('R'):    cur_moveto(0, 0, C("  Moving to top of text ...\n"));
      break;

case ctrl('Q'):    scr_updateline(0, C("^QQ - press key to be repeated\n"), 1, ( - 1));
      scr_dolineupdates();
      c = form_escapecode((*sys_rdch)());
      if (c == ctrl('Q') || c == ctrl('K') || c == ctrl('O') || c == ctrl('P') || c == ctrl('J')) {
          error0(C("A menu cannot be repeated"));
          break;
        }

case ctrl(']'):  
case ctrl('Z'):  
case ctrl('W'):    {
        int rate =  - 1;
        do
        {
          {
            meta_save *lev = sys_inlevel();
            edit_obey_main(c);
            while ((*sys_keywaiting)() && lev != sys_inlevel())
                edit_obey_main((*sys_rdch)());
            text_update();
            scr_dolineupdates();
            if (rate ==  - 1) {
                scr_updateline(0, C("Press 0-9 to vary speed, SPACE to stop\n"), 1, ( - 1));
                rate = 0;
              }
            if (rptstop) break;
            if ((*sys_keywait)(rate)) {
                int ch = (*sys_rdch)();
                if ('0' <= ch && ch <= '9')
                {
                  rate = 10 * (ch + 1 - '0');
                }
                else
                {
                  break;
                }

              }
            }
        } while (1);
      }
      break;

case ctrl('V'):    if (Pling(marker_y + 13) < 0)
      {
        error0(C("No previous find or block operation"));
      }
      else
      {
        cur_marker(13);
      }

      break;

case ctrl('F'):    find(1);
      break;

case ctrl('A'):    find(2);
      break;

case ctrl('B'):  
case ctrl('K'):    c = ( c == ctrl('B') ? '9' + 1 : '9' + 2 );

case '0':  
case '1':  
case '2':  
case '3':  
case '4':  
case '5':  
case '6':  
case '7':  
case '8':  
case '9':    c = c - '0';
      if (Pling(marker_y + c) < 0)
      {
        error1(C("Marker %s has not been set\n"), Pling(marker_name + c));
      }
      else
      {
        {
          message1(C("  Moving to marker <%C> ...\n"), GETBYTE(C("0123456789BK"), (c + 1)));
          cur_marker(c);
          Pling(marker_hidden + c) = 0;
          text_update_info = text_update_info | 7;
        }
      }

      break;

case ctrl('G'):  
case ctrl('T'):  
case ctrl('Y'):    {
        int curhere = filecol;
        int curend;
        if (browsemode()) break;
        cur_endofline();
        curend = filecol;
        filecol = curhere;
        {
          int i;
          for (i = curhere; i <= curend - 1; i++)
          cur_delchar_backwards();
        }
      }
      textpush(0);
      break;

case 0x7F:    if ((!(browsemode()))) {
          while (filecol != 0)
          {
            {
              cur_left();
              cur_delchar();
            }
          }
          ;
          textpush(0);
        }
      };
  }
}


void edit_obey_tab(int indent)
{
  if (!(browsemode())) {
      int newline_done = 0;
      int col = filecol + 1;
      if (indent) {
          if (fileline == 0 && filecol == 0) return;
          if (filecol != 0) {
              ins_ch_line(CH_LINE);
              cur_right();
            }
          do
          {
            {
              textditto();
              if (TEXTGET(textspace, (textcur + filecol)) != ' ' &&
                  TEXTGET(textspace, (textcur + filecol)) != ctrl('I')) break;
              cur_right();
            }
          } while (1);
          cur_delchar();
          return;
        }

tryagain:    if (!(t_insertmode)) goto replacemode;
      do
      {
        {
          if (col > right_margin) goto nonefound;
          if (GETBYTE(tabbuf, col) == '!') break;
          col = col + 1;
        }
      } while (1);

endofline:    {
        int i;
        for (i = filecol + 1; i <= col; i++)
        {
          cur_inschar(' ');
          cur_right();
        }
      }
      return;

nonefound:    if (newline_done) return;
      ws_carriage_return(CH_LINE);
      newline_done = 1;
      goto tryagain;

replacemode:    do
      {
        {
          if (col > right_margin) goto nonefound;
          if (GETBYTE(tabbuf, col) == '!') break;
          col = col + 1;
        }
      } while (1);
      {
        int i;
        for (i = filecol + 1; i <= col; i++)
        {
          int c = TEXTGET(textspace, (textcur + filecol));
          if (c == CH_LINE || c >= CH_LINEEND) goto endofline;
          cur_right();
        }
      }
    }
  }


void ws_carriage_return(int eolchar)
{
  if (!(browsemode())) {
      if (!(t_insertmode)) goto replacemode;
      ins_ch_line(eolchar);
      while (filecol > 0 && TEXTGET(textspace, (textcur + (filecol - 1))) == ' ')
      {
        {
          cur_left();
          cur_delchar();
        }
      }
      ;
      cur_right();

insert_accross:    if (!(t_marrel)) {
          int i;
          for (i = filecol + 1; i <= left_margin; i++)
          {
            cur_inschar(' ');
            cur_right();
          }
        }
      return;

replacemode:    {
        int lin = fileline;
        cur_down();
        if (lin == fileline)
        {
          {
            cur_endofline();
            ins_ch_line(eolchar);
            cur_right();
          }
        }
        else
        {
          filecol = 0;
        }

        if (!(t_marrel)) {
            int i;
            for (i = 1; i <= left_margin; i++)
            {
              int ch = TEXTGET(textspace, (textcur + filecol));
              if (ch == CH_LINE || ch >= CH_LINEEND) goto insert_accross;
              cur_right();
            }
          }
        }
    }
  }


int browsemode()
{
if (!(browse)) {   return 0;} else {
{{
    error0(C("Can't do that in BROWSE mode\n"));
    return 1;
  }
}};
}


void justify_line()
{
  return;
}


int wrap(one_arg *newline_op, int left)
{
  {
    int col = filecol;
    int col2 = filecol;
    do
    {
      {
        int ch;
        col2 = col2 - 1;
        if (col2 <= left) return 0;
        ch = TEXTGET(textspace, (textcur + col2));
        if ((ch == ' ' || ch == CH_SOFTSPACE) && col2 < right_margin) break;
        }
    } while (1);
    col2 = col2 + 2;
    {
      int i;
      for (i = col2; i <= col; i++)
      cur_left();
    }
    if (kosher_files) while (filecol > 0 && TEXTGET(textspace, (textcur + (filecol - 1))) == ' ')
      {
        {
          cur_left();
          cur_delchar();
        }
      }
      ;
    (*newline_op)(( kosher_files ? CH_LINE : CH_LINEEND ));
    cur_right();
    {
      int i;
      for (i = 1; i <= left_margin; i++)
      {
        cur_inschar(' ');
        cur_right();
      }
    }
    {
      int i;
      for (i = col2; i <= col; i++)
      cur_right();
    }
    return TEXTGET(textspace, (textcur + filecol)) != CH_EOF;
  }
}


int lineend(int c)
{
  return c == CH_LINE || (c >= CH_LINEEND && c != CH_EOF);
}


int fileend(int c)
{
  return c == CH_EOF;
}


int whitespace(int c)
{
  return c == ' ' || c == ctrl('I');
}


int paraend(int c)
{
  return lineend(c) || _valof0(&c);
}


void paragraph_justify()
{
    int left = filecol;
    int llines = 0;
    if (browsemode()) return;
    if (!(t_wordwrap)) 
    {   error0(
            C("^B: Please turn wordwrap on (^OW) before justifying paragraphs"));
        return;
    }
    while (lineend(TEXTGET(textspace, (textcur + filecol))))
        cur_right();
    do
    {   cur_endofline();
        llines = llines + 1;
        while (filecol > right_margin)
        {   if (wrap(cur_inschar, left)) cur_endofline();
            else break;

        }
        ;
        left = left_margin;
        if (checkint() || fileend(TEXTGET(textspace, (textcur + filecol)))) break;
        cur_delchar();
        if (paraend(TEXTGET(textspace, (textcur + filecol))) || llines > 15)
        {   cur_inschar(CH_LINE);
            break;
        }
        while (whitespace(TEXTGET(textspace, (textcur + filecol))))
            cur_delchar();
        cur_inschar(' ');
    } while (1);
    textpush(0);
}


int screeninc(int ch, int pos)
{
    ch = ch & 0x7F;
    return ch >= 32 ? pos + 1 :
           ch == ctrl('I') ? (pos + 8) &  - 8 :
           2;
}


int screenpos(int filepos)
{
    int pos = 0;
    int i;
    for (i = 0; i <= filecol - 1; i++)
        pos = screeninc(TEXTGET(textspace, (textcur + i)), pos);
    return pos;
}


void cur_vertical(no_args *cur_up_or_down)
{
  {
    int dstpos = screenpos(filecol);
    (*cur_up_or_down)();
    { int scrpos = 0;
      int filepos = 0;
      do
      {   if (scrpos >= dstpos) break;
          if (eol(TEXTGET(textspace, (textcur + filepos)))) break;
          scrpos = screeninc(TEXTGET(textspace, (textcur + filepos)), scrpos);
          filepos = filepos + 1;
      } while (1);
      if (scrpos > dstpos + 4) filepos = filepos - 1;
      while (filepos < filecol) cur_left();
      while (filepos > filecol) cur_right();
    }
  }
}


int _valof0(int *arg0)
{
    int c = *arg0;
  switch(c)
  {

case '.':  
case ',':  
case ':':  
case ';':  
case CH_EOF:  
case '+':  
case '-':  
case '/':  
case '*':  
case '%':  
case ' ':  
case ctrl('I'):
      *arg0 = c;
      return 1;

default:
      *arg0 = c;
      return 0;
  }
  *arg0 = c;
}

void block_menu()
{
    cmd_simple0(0, C("-----------------------------B L O C K   M E N U--------------------------------\n"));
    cmd_simple0(0, C("---Saving Files---|--Block Operations--|---File Operations----|---Other Menus---\n"));
    cmd_simple0(0, C(" X Save and exit  |B  Begin   K  End   | R Read from file     | (from Main only)\n"));
    cmd_simple0(0, C(" Q Abandon edits  |H  Hide / Display   | W Write block to file|^J Help  ^K Block\n"));
    cmd_simple1(0, C(" S Save and reedit|C  Copy    Y  Delete| %s        |^Q Quick ^P CtlCh\n"), (( wspl_status != 1 ? C("L Lisp system") : C("             ") )));
    cmd_simple1(0, C(" D Done, save     |V  Move             | ^ %s     |^O Onscreen\n"), (( !(splitallowed) ? C("              ") : ( t_split ? C("Move Splitline") : C("Split Screen  ") ) )));
    cmd_simple1(0, C("--Place  Markers--|N  Column   %s| M obey Meta file     |Space bar returns\n"), (( t_column ? C("off (ON)") : C("on (OFF)") )));
    if (os_call_char >= 0)
    {
      cmd_simple3(0, C("0-9 Set/hide # 0-9|F  Fold    G unfold |%s%c %s|you to Main Menu.\n"), (( os_call_char > 31 ? C(" ") : C("") )), os_call_char, C("call to Op Sys     "));
    }
    else
    {
      cmd_simple0(0, C("0-9 Set/hide # 0-9|F  Fold    G unfold |                      |you to Main Menu.\n"));
    }

    if (helplevel < 3) cmd_simple0(0, C("--------------------------------------------------------------------------------\n"));
}

int _array2 = 0;
int _array3 = 0;
int _array4 = 0;
int _array5 = 0;

void edit_obey_block()
{
  {
    int save_on_exit = updated || srcname_not_dstname;
    int c = popupmenu(C("^K - hit any 'block' command key\n"),
                      C("^K - hit any 'block' command key      (or press ? for list of commands)\n"),
                      C("^K - these are the commands available:\n"),
                      block_menu);
    if (('A' <= c && c <= 'Z') || ('a' <= c && c <= 'z') || c == '^') c = ctrl(c);
    if (c == os_call_char) {
        int v = singleton(_array2, 1);
        PUTBYTE(v, 0, 1);
        PUTBYTE(v, 1, c);
        ws_os_call(v);
        return;
      }
    switch(c)
    {

default:    message0(C("  Not a ^K command - ignored\n"));
      (*sys_keywait)(450);
      break;

case ':':  
case '*':    if (processbufallowed) send_line_to_process(escapetwid);
      break;

case ' ':    break;

case ctrl('L'):    wspl(1);
      break;

case ctrl('I'):    edit_obey_tab(1);
      break;

case ctrl('Q'):    if (browse)
      {
        {
          message0(C("  Exiting ...\n"));
          text_finish(source_filename, 2);
        }
      }
      else
      {
        {
          int c;
          if (!(updated)) {
              message1(C("  \"%S\" has not been altered\n"), source_filename);
              text_finish(source_filename, 2);
              goto reentering;
            }
          message1(C("Abandoning \"%S\" - are you sure you want this?\n"), source_filename);
          scr_dolineupdates();
          c = (*sys_rdch)();
          if (c == 'y' || c == 'Y' || c == ctrl('Y'))
          {
              message0(C("  Edit abandoned\n"));
              text_finish(source_filename, 2);
          }
          else break;
        }
      }

      goto reentering;

case ctrl('D'):    if (browse) {
          error0(C("Use ^KQ to finish edit in BROWSE mode"));
          break;
        }
      message1(( !(save_on_exit) ? C("  \"%S\" not updated ...\n") : C("  Saving \"%S\" ...\n") ), source_filename);
      text_finish(source_filename, (( save_on_exit ? 1 : 2 )));

reentering:    killmarkers();
      initialise_toggles();
      message0(( t_split ? C("\n") : C("Editing no file\n") ));
      {
        int answ;
        int v = singleton(_array3, 31);
        int browsewanted;
        int inbuf;
        int inbuf2;
        inbuf = getvec(80 / 4);
        srcname_not_dstname = 0;

retry:    browsewanted = 0;
        inbuf2 = getvec(80 / 4);
        cmd_init(v);
        cmd_simple0(2, ( t_split ? C("Hit return to cancel window\n") : C("Hit return to exit editor\n") ));
        t_editing = 0;
        answ = request_filename(inbuf, C("Name of next file? "));
        t_editing = 1;
        if (answ == ctrl('U') || GETBYTE(qbuf_file, 0) == CH_LINE) {
            freevec(inbuf);
            freevec(inbuf2);
            cmd_finish();
            goto exiting;
          }
        if (answ == CH_LINE) {
            int dud = singleton(_array4, 3);
            PUTBYTE(dud, 0, CH_LINE);
            browsewanted = cmd_query(inbuf2, 78, dud, C("Browse (Y/N):"), 0);
          }
        cmd_finish();
        freevec(inbuf2);
        {
          int i = 0;
          do
          {
            {
              int c = GETBYTE(qbuf_file, i);
              if (c == CH_LINE) break;
              i = i + 1;
              PUTBYTE(inbuf, i, c);
            }
          } while (1);
          PUTBYTE(inbuf, 0, i);
        }
        message1(C("  Opening \"%S\" ...\n"), inbuf);
        {
          int oldname = source_filename;
          answ = text_init(inbuf, textspace, textmax, 0);
          if (!(answ)) goto retry;
          freevec(oldname);
        }
        browse = browsewanted;
      }
      break;

case ctrl('X'):    if (browse) {
          error0(C("Use ^KQ to exit when in BROWSE mode"));
          break;
        }
      message1(( !(save_on_exit) ? C("  \"%S\" not updated ...\n") : ( t_split ? C("  Saving \"%S\" and cancelling window ...\n") : C("  Saving \"%S\" and exiting ...\n") ) ), source_filename);
      text_finish(source_filename, (( save_on_exit ? 1 : 2 )));
      (*sys_keywaiting)();
      if (checkint()) goto reentering;

exiting:    killmarkers();
      freevec(source_filename);
      if (t_split)
      {
        {
          t_split = 0;
          freevec(textspace);
          textspace = 0;
          swapbufs();
        }
      }
      else
      {
        t_editing = 0;
      }

      break;

case ctrl('S'):    {
        int save_fc = filecol;
        int save_fl = fileline + lines_rolled_past;
        int save_ttvl = text_top_vis_line;
        if (browse) {
            error0(C("You cannot save the file in BROWSE mode"));
            break;
          }
        if (!(updated)) {
            message1(C("  \"%S\" has not been altered\n"), source_filename);
            (*sys_keywait)(300);
            break;
          }
        message1(C("  Saving \"%S\" ...\n"), source_filename);
        lines_rolled_past = 0;
        text_finish(source_filename, 1);
        message1(C("  Re-opening \"%S\" ...\n"), source_filename);
        if (!(text_init(source_filename, textspace, textmax, 0))) {
            error0(C("Cannot reopen files - Exiting"));
            goto exiting;
          }
        {
          int i;
          for (i = 1; i <= save_fl; i++)
          cur_down();
        }
        {
          int i;
          for (i = 1; i <= save_fc; i++)
          cur_right();
        }
        text_top_vis_line = save_ttvl;
        updated = 0;
        text_update_info = text_update_info | 15;
      }
      break;

case ctrl('M'):    {
        int v = singleton(_array5, 1+3*10);
        int answ;
        int inbuf = getvec(80 / 4);
        cmd_init(v);
        cmd_simple0(2, C("Input a filename.\n"));
        cmd_simple0(2, C("The file will be read and the characters in the file obeyed\n"));
        cmd_simple0(2, C("as if you had typed them at the keyoard.\n"));
        cmd_simple0(2, C("Hit return to cancel command.\n"));
        answ = request_filename(inbuf, C("Name of file? "));
        cmd_finish();
        message1(C("  Opening and obeying \"%S\" ...\n"), inbuf);
        if (answ != ctrl('U') && GETBYTE(qbuf_file, 0) != CH_LINE) {
            {
              int ptr = 0;
              do
              {
                {
                  int c = GETBYTE(qbuf_file, ptr);
                  if (c == CH_LINE) break;
                  ptr = ptr + 1;
                  PUTBYTE(inbuf, ptr, c);
                }
              } while (1);
              PUTBYTE(inbuf, 0, ptr);
            }
            meta_file(inbuf, 1);
            freevec(inbuf);
          }
        }
      break;

case ctrl('N'):    t_column = !(t_column);
      text_update_info = text_update_info | 7;
      break;

case ctrl('H'):    text_update_info = text_update_info | 7;
      Pling(marker_hidden + 10) = !(Pling(marker_hidden + 10));
      Pling(marker_hidden + 11) = !(Pling(marker_hidden + 11));
      if (Pling(marker_alternate + 10) || Pling(marker_alternate + 11)) {
          swapbufs();
          text_update();
          swapbufs();
        }
      break;

case ctrl('^'):    edit_obey_split();
      if ((scroll_top_line == text_top_scr_line && scroll_bot_line - scr_y_of_split < 5) || (scr_y_of_split < text_top_scr_line && scr_y_of_split - scroll_top_line < 5)) {
          message0(C("  The other window is of minimum size\n"));
          (*sys_keywait)(200);
          break;
        }
      if (scr_y_of_split < text_top_scr_line && text_top_vis_line == 0) (*scr_hardscroll_hint)( - 1, text_top_scr_line + 1, text_bot_scr_line);
      break;

case ctrl('R'):    if (notbrowse()) block_readfile();
      break;

case ctrl('W'):    block_writefile();
      break;

case ctrl('C'):    if (notbrowse()) block_copy();
      break;

case ctrl('Y'):    if (notbrowse()) block_delete();
      break;

case ctrl('V'):    if (notbrowse()) block_move();
      break;

case ctrl('F'):    if (notbrowse()) block_fold();
      break;

case ctrl('G'):    if (notbrowse()) block_unfold();
      break;

case ctrl('B'):  
case ctrl('K'):    c = '0' + (( c == ctrl('B') ? 10 : 11 ));

case '0':  
case '1':  
case '2':  
case '3':  
case '4':  
case '5':  
case '6':  
case '7':  
case '8':  
case '9':    c = c - '0';
      if (Pling(marker_x + c) == filecol && Pling(marker_y + c) == fileline && (!(Pling(marker_alternate + c))))
      {
        Pling(marker_hidden + c) = !(Pling(marker_hidden + c));
      }
      else
      {
        {
          if (Pling(marker_y + c) >= 0 && (!(Pling(marker_hidden + c))) && (Pling(marker_alternate + c))) {
              Pling(marker_hidden + c) = 1;
              swapbufs();
              text_update();
              swapbufs();
            }
          Pling(marker_alternate + c) = 0;
          Pling(marker_hidden + c) = 0;
          Pling(marker_x + c) = filecol;
          Pling(marker_y + c) = fileline;
        }
      }

      text_update_info = text_update_info | 7;
      break;
    };
  }
}


void killmarkers()
{
  {
    {
      int i;
      for (i = 0; i <= (17) - 1; i++)
      if (Pling(marker_y + i) >= 0 && (!(Pling(marker_alternate + i)))) {
          Pling(marker_y + i) =  - 1;
          Pling(marker_hidden + i) = 0;
          Pling(marker_alternate + i) = 0;
        }
      }
  }
}


void onscreen_menu()
{
  {
    int soff = C("off (ON)");
    int son = C("on (OFF)");
    cmd_simple0(0, C("-----------------------O N S C R E E N   M E N U--------------------------------\n"));
    cmd_simple0(0, C("--Margins & Tabs--|----Toggles---------|----Miscellaneous-----|---Other Menus---\n"));
    cmd_simple1(0, C("L set Left margin |T rulr line %s|C Center text on line | (from Main only)\n"), (( t_ruler ? soff : son )));
    cmd_simple1(0, C("R set Right margin|W wordwrap  %s|                      |^J Help  ^K Block\n"), (( t_wordwrap ? soff : son )));
    cmd_simple2(0, C("X %s |() br flash %s|S redraw Screen       |^Q Quick ^P CtlCh\n"), (( !(t_marrel) ? C("Release margins") : C("unRelse margins") )), (( t_bracket ? soff : son )));
    cmd_simple2(0, C("I set tabstop     |V Vari-tabs %s|%s|^O Onscreen\n"), (( t_tabindent ? son : soff )), C("                      ")  );
    cmd_simple0(0, C("N clear tabstop   |                    |                      |Space bar returns\n"));
    cmd_simple0(0, C("F set margins and tabstops from current line in File          |you to Main Menu.\n"));
    if (helplevel < 3) cmd_simple0(0, C("--------------------------------------------------------------------------------\n"));
    }
}


void menu2()
{
  {
    cmd_simple0(2, C("^U=cancel, ESC=cursor column\n"));
    cmd_simple1(0, C("Current left margin is %n\n"), left_margin + 1);
    message0(C("Enter the column number for the new left margin\n"));
  }
}


void menu3()
{
  {
    cmd_simple0(2, C("^U=cancel, ESC=cursor column\n"));
    cmd_simple1(0, C("Current right margin is %n\n"), right_margin + 1);
    message0(C("Enter the column number for the new right margin\n"));
  }
}


void menu4()
{
  {
    cmd_simple0(2, C("^U=cancel, ESC=cursor column\n"));
    message0(C("Enter the column number of a new tabstop\n"));
  }
}


void menu5()
{
  {
    cmd_simple0(2, C("^U=cancel, ESC=cursor column\n"));
    message0(C("Enter column number of tabstop to clear:\n"));
  }
}


void edit_obey_onscreen()
{
  {
    int c = popupmenu(C("^O - press an 'onscreen' command\n"),
                      C("^O - press an 'onscreen' command      (or press ? for list of commands)\n"),
                      C("^O - these are the available commands:\n"),
                      onscreen_menu);
    if (('A' <= c && c <= 'Z') || ('a' <= c && c <= 'z')) c = ctrl(c);
    switch(c)
    {

default:    message0(C("  Not a ^O command - ignored\n"));
      (*sys_keywait)(450);
      return;

case ' ':
      return;

case ctrl('S'):
      scr_jumbled();
      break;

case ctrl('V'):
      t_tabindent = !(t_tabindent);
      build_tabline();
      break;

case ctrl('X'):
      t_marrel = !(t_marrel);
      build_tabline();
      break;

case ctrl('J'):
      t_justify = !(t_justify);
      break;

case ctrl('W'):
      t_wordwrap = !(t_wordwrap);
      break;

case ctrl('T'):
      t_ruler = !(t_ruler);
      break;

case '(':  
case ')':
      t_bracket = !(t_bracket);
      break;

case ctrl('L'):
      { int answ = cmd_query_numeric(menu2, C("New left margin? "));
        if (answ == ctrl('U')) break;
        if (GETBYTE(qbuf_line, 0) == CH_LINE) left_margin = filecol;
        else left_margin = result2 - 1;
        build_tabline();
        break;
      }

case ctrl('R'):
      { int answ = cmd_query_numeric(menu3, C("New right margin? "));
        if (answ == ctrl('U')) break;
        if (GETBYTE(qbuf_line, 0) == CH_LINE) right_margin = filecol;
        else right_margin = result2 - 1;
        build_tabline();
        break;
      }

case ctrl('I'):
      { int answ = cmd_query_numeric(menu4, C("New tabstop column? "));
        int col = ( GETBYTE(qbuf_line, 0) == CH_LINE ? filecol : result2 );
        if (answ == ctrl('U')) break;
        if (col < 0 || col > 240)
        {   error1(C("Cannot put a tabstop in column %n"), col);
            break;
        }
        PUTBYTE(tabbuf, col, '!');
        build_tabline();
      }
      break;

case ctrl('N'):
      { int answ = cmd_query_numeric(menu5, C("Tabstop to clear? "));
        int col = ( GETBYTE(qbuf_line, 0) == CH_LINE ? filecol : result2 );
        if (answ == ctrl('U')) break;
        if (col < 0 || col > 240) break;
        PUTBYTE(tabbuf, col, ' ');
        build_tabline();
      }
      break;

case ctrl('F'):
      { int col = 0;
        int leftyet = 0;
        do
        {   int ch = TEXTGET(textspace, (textcur + col));
            if (col > 240) break;
            if (ch != ' ' &&
                ch != ctrl('I') &&
                !leftyet)
            {   left_margin = col;
                leftyet = 1;
            }
            if (ch == '!' ||
                ch == '#' ||
                ch == '-') PUTBYTE(tabbuf, col, ch);
            if (ch == CH_LINE || ch >= CH_LINEEND) break;
            col = col + 1;
        } while (1);
        right_margin = col - 1;
        while (TEXTGET(textspace, (textcur + right_margin)) == ' ' ||
               TEXTGET(textspace, (textcur + right_margin)) == ctrl('I'))
          right_margin = right_margin - 1;
        build_tabline();
      }
      break;

case ctrl('C'):
      if (notbrowse())
      {   int rmarg;
          int c;
          int lmarg;
          int col = filecol;
          cur_endofline();
          rmarg = filecol;
          lmarg = 0;
          do
          {   c = TEXTGET(textspace, (textcur + lmarg));
              if ((c == ' ' || c == ctrl('I')) && lmarg < rmarg)
                lmarg = lmarg + 1;
              else break;
          } while (1);
          filecol = 0;
          while ((right_margin - rmarg) > (lmarg - left_margin))
          {   col = col + 1;
              rmarg = rmarg + 1;
              lmarg = lmarg + 1;
              cur_inschar(' ');
          }
          while ((right_margin - rmarg) < (lmarg - left_margin))
          {   col = col - 1;
              rmarg = rmarg - 1;
              lmarg = lmarg - 1;
              if (lmarg == 0) break;
              cur_delchar();
          }
          { int i;
            for (i = 1; i <= 240; i++)
            {
              if (filecol >= col) break;
              cur_right();
            }
          }
      }
      break;

case '0':     /* These were for screen mode changes back in BBC micro days */
case '1':  
case '2':  
case '3':  
case '4':  
case '5':  
case '6':  
case '7':  
case '8':  
case '9':    return;
    };
  }
}


void print_menu()
{
  {
    cmd_simple0(0, C("  ANY single character (except space) now entered at the keyboard,\n"));
    cmd_simple0(0, C("  including a control character,\n"));
    cmd_simple0(0, C("  will be entered into the text.\n"));
    cmd_simple0(0, C("--------------------------------------------------------------------------------\n"));
  }
}


void edit_obey_print()
{
  if (notbrowse()) {
      int c = popupmenu(C("^P - enter control char into text\n"),
                        C("^P - enter control char into text     (or press ? for explanation)\n"),
                        C("------------------- ^P  Entering Literal Control Characters --------------------\n"),
                        print_menu);
      if (c == ' ') return;
      if (t_insertmode)
      {
        cur_inschar(c);
      }
      else
      {
        cur_replacechar(c);
      }

      cur_right();
    }
  }


void send_line_to_process(int send_routine)
{
  {
    return;
  }
}


void send_block_to_process()
{
  {
    return;
  }
}


int check_processes_for_output()
{
  {
    return 0;
  }
}


void receive_process_output(int buffer, int len, int maxlen)
{
  {
    return;
  }
}


void help_processbuf()
{
  {
    return;
  }
}


void swapbufs()
{
  {
    int t;
    FILE *tf;
    {
      int i;
      for (i = 0; i <= (17) - 1; i++)
      if (Pling(marker_y + i) >= 0 && i != 15 && i != 16) Pling(marker_alternate + i) = !(Pling(marker_alternate + i));
      }
    text_update_info = text_update_info | 15;
    t = textspace;
    textspace = otherbuf->textspace;
    otherbuf->textspace = t;
    t = textmax;
    textmax = otherbuf->textmax;
    otherbuf->textmax = t;
    t = textend;
    textend = otherbuf->textend;
    otherbuf->textend = t;
    t = textcur;
    textcur = otherbuf->textcur;
    otherbuf->textcur = t;
    t = textsp;
    textsp = otherbuf->textsp;
    otherbuf->textsp = t;
    t = textstart;
    textstart = otherbuf->textstart;
    otherbuf->textstart = t;
    t = displaycol;
    displaycol = otherbuf->displaycol;
    otherbuf->displaycol = t;
    t = fileline;
    fileline = otherbuf->fileline;
    otherbuf->fileline = t;
    t = filecol;
    filecol = otherbuf->filecol;
    otherbuf->filecol = t;
    t = text_top_scr_line;
    text_top_scr_line = otherbuf->text_top_scr_line;
    otherbuf->text_top_scr_line = t;
    t = text_bot_scr_line;
    text_bot_scr_line = otherbuf->text_bot_scr_line;
    otherbuf->text_bot_scr_line = t;
    t = t_insertmode;
    t_insertmode = otherbuf->insertmode;
    otherbuf->insertmode = t;
    t = t_document;
    t_document = otherbuf->document;
    otherbuf->document = t;
    t = source_filename;
    source_filename = otherbuf->source_filename;
    otherbuf->source_filename = t;
    t = browse;
    browse = otherbuf->browse;
    otherbuf->browse = t;
    t = updated;
    updated = otherbuf->updated;
    otherbuf->updated = t;
    tf = scb_src;
    scb_src = otherbuf->scb_src;
    otherbuf->scb_src = tf;
    tf = scb_dst;
    scb_dst = otherbuf->scb_dst;
    otherbuf->scb_dst = tf;
    t = name_dst;
    name_dst = otherbuf->name_dst;
    otherbuf->name_dst = t;
    t = scb_src_ptr;
    scb_src_ptr = otherbuf->scb_src_ptr;
    otherbuf->scb_src_ptr = t;
    t = scb_dst_ptr;
    scb_dst_ptr = otherbuf->scb_dst_ptr;
    otherbuf->scb_dst_ptr = t;
    t = text_top_vis_line;
    text_top_vis_line = otherbuf->text_top_vis_line;
    otherbuf->text_top_vis_line = t;
    t = srcname_not_dstname;
    srcname_not_dstname = otherbuf->srcname_not_dstname;
    otherbuf->srcname_not_dstname = t;
    t = lines_rolled_past;
    lines_rolled_past = otherbuf->lines_rolled_past;
    otherbuf->lines_rolled_past = t;
    t = t_wordwrap;
    t_wordwrap = otherbuf->wordwrap;
    otherbuf->wordwrap = t;
    t = t_justify;
    t_justify = otherbuf->justify;
    otherbuf->justify = t;
    t = t_varitabs;
    t_varitabs = otherbuf->varitabs;
    otherbuf->varitabs = t;
    t = t_hyphhelp;
    t_hyphhelp = otherbuf->hyphhelp;
    otherbuf->hyphhelp = t;
    t = t_softhyph;
    t_softhyph = otherbuf->softhyph;
    otherbuf->softhyph = t;
    t = t_printdisp;
    t_printdisp = otherbuf->printdisp;
    otherbuf->printdisp = t;
    t = t_pagebreak;
    t_pagebreak = otherbuf->pagebreak;
    otherbuf->pagebreak = t;
    t = t_bracket;
    t_bracket = otherbuf->bracket;
    otherbuf->bracket = t;
    t = folded_block;
    folded_block = otherbuf->foldedblock;
    otherbuf->foldedblock = t;
    t = folded_len;
    folded_len = otherbuf->folded_len;
    otherbuf->folded_len = t;
    t = Pling(marker_x + 15);
    Pling(marker_x + 15) = otherbuf->marker_x;
    otherbuf->marker_x = t;
    t = Pling(marker_y + 15);
    Pling(marker_y + 15) = otherbuf->marker_y;
    otherbuf->marker_y = t;
    t = twid;
    twid = otherbuf->twid;
    otherbuf->twid = t;
    t = Pling(marker_x + 16);
    Pling(marker_x + 16) = otherbuf->marker_x_16;
    otherbuf->marker_x_16 = t;
    t = Pling(marker_y + 16);
    Pling(marker_y + 16) = otherbuf->marker_y_16;
    otherbuf->marker_y_16 = t;
  }
}


int split_is_allowed()
{
  {
    if (splitallowed)
    {
      return 1;
    }
    else
    {
      {
        error0(C("Split screen not allowed."));
        return 0;
      }
    }

  }
}


int _array6 = 0;
int _array7 = 0;

void edit_obey_split()
{
  if (split_is_allowed()) {
      if (!(t_split))
      {
        {
          int v = singleton(_array6, 41);
          int trysplit = (scroll_bot_line - scroll_top_line) / 2 + scroll_top_line;
          int inbuf = getvec(80 / 4);
          int inbuf2 = getvec(80 / 4);
          int browsewanted = 0;
          int answ;
          if (otherbuf->textspace == 0) {
              int spare = getvec(3000);
              otherbuf->textmax = textmax;
              otherbuf->textspace = getvec(textmax + 5);
              if (spare != 0) freevec(spare);
              if (otherbuf->textspace == 0) {
                  error0(C("Not enough workspace - cannot split screen"));
                  freevec(inbuf);
                  freevec(inbuf2);
                  return;
                }
              }
          message0(C("Splitting screen:\n"));
          cmd_init(v);
          cmd_simple0(3, C("Using this command you can edit or inspect two files at once\n"));
          cmd_simple0(3, C("Please give the new file a name, even if you do not intend to save it\n"));
          answ = request_filename(inbuf, C("Name of new file? "));
          if (answ == ctrl('U') || GETBYTE(qbuf_file, 0) == CH_LINE) {
              cmd_finish();
              freevec(inbuf);
              freevec(inbuf2);
              freevec(otherbuf->textspace);
              otherbuf->textspace = 0;
              message0(C("  Splitscreen request cancelled\n"));
              (*sys_keywait)(200);
              return;
            }
          if (answ != ESCAPE) {
              int dud = singleton(_array7, 3);
              PUTBYTE(dud, 0, CH_LINE);
              cmd_simple0(3, C("If you specify browse you will not be able to change the file\n"));
              browsewanted = cmd_query(inbuf2, 78, dud, C("Browse (Y/N):"), 0);
            }
          cmd_finish();
          freevec(inbuf2);
          swapbufs();
          {
            int i = 0;
            do
            {
              {
                int c = GETBYTE(qbuf_file, i);
                if (c == CH_LINE) break;
                i = i + 1;
                PUTBYTE(inbuf, i, c);
              }
            } while (1);
            PUTBYTE(inbuf, 0, i);
          }
          message1(C("  Opening \"%S\" ...\n"), inbuf);
          srcname_not_dstname = 0;
          initialise_toggles();
          answ = text_init(inbuf, textspace, textmax, 0);
          if (!(answ)) {
              freevec(inbuf);
              swapbufs();
              freevec(otherbuf->textspace);
              otherbuf->textspace = 0;
              message0(C("  Splitscreen request cancelled\n"));
              (*sys_keywait)(250);
              return;
            }
          t_split = 1;
          if (twid == 0) browse = browsewanted;
          scr_y_of_split = trysplit;
          text_top_scr_line = trysplit + 1;
          text_bot_scr_line = ymax;
        }
      }
      else
      {
        {
          scr_y_of_split = scr_y_of_split + (( text_top_scr_line < scr_y_of_split ? 1 :  - 1 ));
        }
      }

    }
  }


void edit_obey_swap()
{
  if (!(t_split))
  {
    edit_obey_split();
  }
  else
  {
    {
      text_update();
      swapbufs();
    }
  }

}


void initialise_toggles()
{
    displaycol = 0;
    fileline = 0;
    filecol = 0;
    t_insertmode = 1;
    t_document = 0;
    updated = 0;
    text_top_vis_line = 0;
    lines_rolled_past = 0;
    t_wordwrap = 0;
    t_justify = 0;
    t_varitabs = 0;
    t_hyphhelp = 0;
    t_softhyph = 0;
    t_printdisp = 0;
    t_pagebreak = 0;
    t_bracket = 1;
    folded_block = 0;
    folded_len = 0;
    Pling(marker_y + 15) =  - 1;
    twid = 0;
    Pling(marker_y + 16) = 0;
}


void help_split()
{
    int v = getvec(100);
    cmd_init(v);
    cmd_simple0(0, C("The split screen facility allows you to edit two files at once\n"));
    cmd_simple0(0, C("    ^^  (control-^) splits the screen\n"));
    cmd_simple0(0, C("You will be prompted for the name of another file to edit,\n"));
    cmd_simple0(0, C("and it will appear in half of the screen.\n"));
    cmd_simple0(0, C("    ^^  (control-^) now swaps the cursor from one half to the other\n"));
    cmd_simple0(0, C("    ^K^ (control-K, ^) increases the size of the current window\n"));
    cmd_simple0(0, C("            by one line\n"));
    cmd_simple0(0, C("Effectively you are provided to with two separate editors\n"));
    cmd_simple0(0, C("To cancel a window, use ^KQ, ^KD or ^KX in the normal way\n"));
    cmd_simple0(0, C("none of these will affect the other window\n"));
    cmd_simple0(0, C("to move data from one window to the other, use a block move (see ^JB)\n"));
    cmd_simple0(0, C("most features of the editor are duplicated in the two windows,\n"));
    cmd_simple0(0, C("but there is only one set of markers to allow this\n"));
    cmd_simple0(0, C("------------------------------------------------------------(press any key)--------\n"));
    message0(C("Splitscreen:\n"));
    (*sys_rdch)();
    cmd_finish();
    freevec(v);
}

int _array8 = 0;
int _array9 = 0;
int _array10 = 0;

void error(int string, int a1, int a2, int a3, int a4, int a5, int a6)
{
    int v1 = singleton(_array8, 1 + 100/4);
    int v2 = singleton(_array9, 3);
    int v3 = singleton(_array10, 3);
    rptstop = 1;
    scr_saveline(0, v2);
    scr_saveline(1, v3);
    formf(v1, 0, 99, C("* * * Error: "));
    formf(v1, formptr, 98, string, a1, a2, a3, a4, a5, a6);
    if (formptr < (ymax - 30) && formptr < 60)
    {
        formf(v1, formptr, 99, C(" * * * Press ESCAPE Key \n"));
        scr_updateline(0, v1, 0, ( - 2));
    }
    else
    {   formf(v1, formptr, 99, C("\n"));
        scr_updateline(0, v1, 0, ( - 1));
        scr_updateline(1, C("* * * Press ESCAPE key \n"), 1, ( - 2));
    }

    do
    {   (*sys_killkbd)();
        scr_dolineupdates();
    } while ((*sys_keywaiting)());
    do
    {   int c = (*sys_rdch)();
        if (c == narrow_flip_char)
        {   new_narrow_offset();
            scr_dolineupdates();
            continue;
        }
        if (c == ESCAPE) break;
    } while (1);
    scr_updateline(0, Pling(v2 + 0), Pling(v2 + 1), Pling(v2 + 2));
    scr_updateline(1, Pling(v3 + 0), Pling(v3 + 1), Pling(v3 + 2));
    scr_dolineupdates();
    if (wspl_status == (4)) wspl_status = (5);
}


void statusline(int s, int a1, int a2, int a3, int a4, int a5, int a6)
{
    formf(statusbuf, 0, xmax, s, a1, a2, a3, a4, a5, a6);
    scr_updateline(0, statusbuf, 0, ( - 1));
}

int _array11 = 0;

void message(int s, int a1, int a2, int a3, int a4, int a5, int a6)
{
    int buffer = singleton(_array11, 1 + 256/4);
    formf(buffer, 0, xmax, s, a1, a2, a3, a4, a5, a6);
    scr_updateline(0, buffer, 0, ( - 1));
    scr_dolineupdates();
}


int checkint()
{
  if (interrupt)
  {
      scr_updateline(0, C("* * * Interrupted  -  press ESCAPE key\n"), 1, ( - 1));
      do
      {   (*sys_killkbd)();
          scr_dolineupdates();
      } while ((*sys_keywaiting)());
      do
      {   interrupt = 0;
      } while (!((*sys_rdch)() == ESCAPE));
      message0(C("\n"));
      return 1;
  }
  else return 0;

}


void cmd_init(int v)
{
    Pling(v + 0) = cmd_savevec;
    Pling(v + 1) = cmd_saveptr;
    Pling(v + 2) = cmd_curline;
    cmd_savevec = v;
    cmd_saveptr = 3;
    cmd_curline = 1;
}


void cmd_simple(int lev, int mes, int a1, int a2, int a3, int a4, int a5)
{
  if (helplevel >= lev)
  {   int v = getvec(101 / 4);
      formf(v, 0, 100, mes, a1, a2, a3, a4, a5);
      PUTBYTE(v, 99, CH_LINE);
      scr_saveline(cmd_curline, cmd_savevec + cmd_saveptr * 1);
      scr_updateline(cmd_curline, v, 0, ( - 1));
      cmd_curline = cmd_curline + 1;
      Pling(cmd_savevec + (cmd_saveptr + 1)) = ~(Pling(cmd_savevec + (cmd_saveptr + 1)));
      cmd_saveptr = cmd_saveptr + 3 * 1;
  }
}


void cmd_finish()
{
    while (cmd_saveptr > 3)
      cmdinternal_unwindline();
    cmd_saveptr = Pling(cmd_savevec + 1);
    cmd_curline = Pling(cmd_savevec + 2);
    cmd_savevec = Pling(cmd_savevec + 0);
}

int _array12 = 0;

void cmdinternal_unwindline()
{
  {
    int wad;
    int bad;
    int type;
    cmd_saveptr = cmd_saveptr - 3 * 1;
    cmd_curline = cmd_curline - 1;
    wad = Pling(cmd_savevec + cmd_saveptr);
    bad = Pling(cmd_savevec + (cmd_saveptr + 1));
    type = Pling(cmd_savevec + (cmd_saveptr + 2 * 1));
    if (bad < 0) {
        int v = singleton(_array12, 3);
        bad = ~(bad);
        scr_saveline(cmd_curline, v);
        freevec(Pling(v + 0));
      }
    scr_updateline(cmd_curline, wad, bad, type);
  }
}

int _array13 = 0;

int cmd_query(int inbuf, int lim, int answbuf, int mes, int ty)
{
/*
 * inbuf must be big enough to hold mes too, lim is its size
 * ty = 0 -> Y/N, ty = 1 -> numeric only 2-> set help level, string
 * ty = 4 -> an oscall may result - usually only a filename request...
 * initially, answbuf%0 must = ch.line
 * returns answer in %0..ch.line of answbuf
 * result is terminating char, or true/false if a Y/N question
 */
    int c;
    int c1;
    int v = singleton(_array13, 4);
    int inptr = GETBYTE(mes, 0);
    int savead = cmd_savevec + cmd_saveptr * 1;
/* restore previous answer to this question */
    { int src = 0;
      int dst = GETBYTE(mes, 0);
      do
      {   c1 = GETBYTE(answbuf, src);
          if (lim <= dst) c1 = 10; /* Truncate silly over-long info */
          PUTBYTE(inbuf, dst, c1);
          src = src + 1;
          dst = dst + 1;
      } while (c1 != 10);
      while (dst < lim)
      {   PUTBYTE(inbuf, dst, c1);
          dst = dst + 1;
      }
    }
    {
      int i;
      for (i = 1; i <= inptr; i++)
      PUTBYTE(inbuf, (i - 1), GETBYTE(mes, i));
    }
    cmd_curline = cmd_curline + 1;  /* noticed by txt_update */
    scr_saveline(cmd_curline, v);
    scr_updateline(cmd_curline, C("\n"), 1, ( - 1));
    cmd_curline = cmd_curline + 1;
    /* inbuf is now set up as the prompt line */
    scr_saveline(cmd_curline - 2, savead);
    for (;;)
    {   c1 = GETBYTE(inbuf, inptr);
        PUTBYTE(inbuf, inptr, CH_LINE);
        scr_updateline(cmd_curline - 2, inbuf, 0, ( - 2));
        scr_dolineupdates();
        c = (*sys_rdch)();
        PUTBYTE(inbuf, inptr, c1);
        if (c == narrow_flip_char)
        {   new_narrow_offset();
            continue;
        }
        if (ty == 0)
        {   /* Y/N question - very simple */
            c = c == 'Y' || c == 'y' || c == ctrl('Y');
            break;
        }
        else
        {   switch(c)
            {

        default:if (c < 32 && c != ctrl('N')) continue;
                goto l;

        case ctrl('P'):
                c = (*sys_rdch)();
                if (c == CH_LINE) continue;

        l:      if (ty == 1)
                {   if (c > '9' || c < '0') continue;
                }
                else
                {   if (ty == 2)
                    {   c = ((c >= '0' && c <= '3') ? c :  - 1 );
                        break;
                    }
                }

                PUTBYTE(inbuf, inptr, c);
                if (inptr < lim) inptr = inptr + 1;
                continue;

        case 0x7F:
                if (inptr > GETBYTE(mes, 0)) inptr = inptr - 1;
                continue;

        case ctrl('Y'):
                inptr = GETBYTE(mes, 0);
                continue;

        case ctrl('H'):
                while (inptr < lim && GETBYTE(inbuf, inptr) != CH_LINE)
                    inptr = inptr + 1;
                continue;

        case ctrl(']'):
                if (!(t_editing)) continue;
                c = TEXTGET(textspace, (textcur + filecol));
                if (c == CH_LINE || c >= CH_LINEEND) continue;
                cur_right();
                text_update();
                goto l;

        case ctrl('W'):
        case ctrl('Z'):
        case ctrl('C'):
        case ctrl('R'):
        case ctrl('E'):
        case ctrl('X'):
        case ctrl('S'):
        case ctrl('D'):
        case ctrl('A'):
        case ctrl('F'):
                if (t_editing)
                {   edit_obey_main(c);
                    text_update();
                }
                continue;

        case CH_LINE:
                continue;

        case ctrl('M'):
                c = CH_LINE;

        case ctrl('U'):
        case ESCAPE:
                PUTBYTE(inbuf, inptr, CH_LINE);
                break;
            }
            break;
        }
    }
    {
      int src = GETBYTE(mes, 0);
      int dst = 0;
      do
      {
          c1 = GETBYTE(inbuf, src);
          PUTBYTE(answbuf, dst, c1);
          src = src + 1;
          dst = dst + 1;
      } while (c1 != 10);
      PUTBYTE(answbuf, dst, c1);
    }
    cmd_curline = cmd_curline - 1;
    scr_updateline(cmd_curline, Pling(v + 0), Pling(v + 1), Pling(v + 2));
    scr_updateline(cmd_curline - 1, inbuf, 0, ( - 1));
    cmd_saveptr = cmd_saveptr + 3 * 1;
    return c;
}


int request_filename(int inbuf, int prompt)
{
  {
    int answ;
    cmd_simple0(2, C("^U=cancel command    ^Y=delete entry   ^H=restore previous answer\n"));
    if (os_call_char >= 0) cmd_simple1(2, C("%c=command to operating system\n"), os_call_char);

retry_after_os_call:    answ = cmd_query(inbuf, 75, qbuf_file, prompt, 3);
    if (GETBYTE(qbuf_file, 0) == os_call_char && answ != ctrl('U')) {
        int v = getvec(80 / 4);
        int i = 0;
        do
        {
          {
            int c = GETBYTE(qbuf_file, i);
            if (c == CH_LINE) break;
            i = i + 1;
            PUTBYTE(v, i, c);
          }
        } while (1);
        PUTBYTE(v, 0, i);
        ws_os_call(v);
        freevec(v);
        cmdinternal_unwindline();
        goto retry_after_os_call;
      }
    return answ;
  }
}

int _array14 = 0;

void request_helplevel()
{
  {
    int v = getvec(3 * 10);
    int v2 = singleton(_array14, 3);
    int inbuf = getvec(80 / 4);
    int answ;
    cmd_init(v);
    message0(C("HELP LEVELS:\n"));
    cmd_simple0(1, C("  3  all  menus and explanations displayed\n"));
    cmd_simple0(1, C("  2  main editing menu (1-control-char commands) suppressed\n"));
    cmd_simple0(1, C("  1  prefix menus (2-character commands) also suppressed\n"));
    cmd_simple0(1, C("  0  command explanations (including this) also suppressed\n"));
    cmd_simple1(0, C("Current Help Level is %N\n"), helplevel);
    PUTBYTE(v2, 0, CH_LINE);
    answ = cmd_query(inbuf, 70, v2, C("Enter SPACE or new help level (0, 1, 2 or 3): "), 2);
    if ('0' <= answ && answ <= '3') helplevel = answ - '0';
    cmd_finish();
    freevec(v);
    freevec(inbuf);
  }
}


int popupmenu(int mes1, int mes2, int mes3, no_args *menu)
{
  {
    int c;
    int reply;
    if ((*sys_keywait)(60)) return (*sys_rdch)();
    message0(mes1);
    reply = (*sys_keywait)(360);
    if ((!(reply)) && helplevel <= 1) message0(mes2);
    if ((!(reply)) && helplevel >= 2)
    {
      c = show_menu(mes3, menu);
    }
    else
    {
      {
  l:    c = (*sys_rdch)();
        if (c == narrow_flip_char) {
            new_narrow_offset();
            scr_dolineupdates();
            goto l;
          }
        if (c == '?' || c == '/') c = show_menu(mes3, menu);
      }
    }

    scr_updateline(0, C("\n"), 1, ( - 1));
    return c;
  }
}


int show_menu(int mes3, no_args *menu)
{
    int c;
    int v = getvec(3 * 20);
    cmd_init(v);
    (*menu)();
l:  message0(mes3);
    c = (*sys_rdch)();
    if (c == narrow_flip_char)
    {   new_narrow_offset();
        goto l;
    }
    cmd_finish();
    freevec(v);
    scr_dolineupdates();
    return c;
}


int cmd_query_numeric(no_args *menu, int prompt)
{
  {
    int v = getvec(20 * 3);
    int answ = 0;
    int inbuf = getvec(80 / 4);
    cmd_init(v);
    (*menu)();
    answ = cmd_query(inbuf, 78, qbuf_line, prompt, 1);
    cmd_finish();
    freevec(inbuf);
    freevec(v);
    result2 = 0;
    {
      int i = 0;
      do
      {
        {
          int c = GETBYTE(qbuf_line, i);
          i = i + 1;
          if (c == CH_LINE) break;
          result2 = result2 * 10 + c - '0';
        }
      } while (1);
    }
    return answ;
  }
}


void build_tabline()
{
  {
    if (right_margin > 240) right_margin = 240;
    if (right_margin < 1) right_margin = 1;
    if (left_margin >= right_margin) left_margin = right_margin - 1;
    if (left_margin < 0) left_margin = 0;
    text_update_info = text_update_info | 8;
    {
      int i;
      for (i = 0; i <= left_margin; i++)
      PUTBYTE(rulerbuf, i, ' ');
    }
    {
      int i;
      for (i = left_margin; i <= right_margin; i++)
      PUTBYTE(rulerbuf, i, '-');
    }
    {
      int i;
      for (i = left_margin; i <= right_margin; i++)
      if (GETBYTE(tabbuf, i) == '!' || GETBYTE(tabbuf, i) == '#') PUTBYTE(rulerbuf, i, GETBYTE(tabbuf, i));
      }
    if (!(t_marrel)) {
        PUTBYTE(rulerbuf, left_margin, 'L');
        PUTBYTE(rulerbuf, right_margin, 'R');
      }
    if (t_tabindent) PUTBYTE(rulerbuf, 0, '>');
    PUTBYTE(rulerbuf, (right_margin + 1), CH_LINE);
  }
}


void sys_init(int v)
{
    if (term_setup())
    {   fprintf(stderr, "Currsor addressing not available on this terminal\n");
        fprintf(stderr, "Unable to continue...\n");
        exit(1);
    }
#ifdef DEBUG
    LOG("xmax = %d ymax = %d\n", xmax, ymax);
#endif
}


void sys_finish()
{
    if (term_enabled) term_close();
}


void sys_videoinit()
{
    o_highlightcur = 0;
    o_highlightblock = 1;
    screencornerallowed = 1;   /* be cautions here! I bet I could code     */
                               /* things to use the corner char...         */
                               /* BEWARE, must be 1 or 0, with 0 ALLOWING. */
    o_colinc = ( xmax < 79 ? 10 : 25 );
    narrow_flip_char = ( xmax < 79 ? ctrl('\\') : 256 );
}


int scr_cleareol()
{
  return 0;
}


int initial_sys_rdch()
{
    for (;;)
    {
        if (keyinptr != keyoutptr)
        {   int c = TEXTGET(keybuf, keyoutptr);
            keyoutptr = (keyoutptr + 1) & ((32) - 1);
            return c;
        }
/*
 * Here I am going to look awaiting a character, so I can switch back
 * and use a blocking getch() in sys_keywaiting, providing I set the
 * non-blocking state back afterwatds. Doing this avoids the need for
 * a busy-wait loop (albeit one with a nanosleep in it) here.
 */
        blocking = TRUE;
        (*sys_keywaiting)();
        blocking = FALSE;
    }
}


void initial_sys_killkbd()
{
    keyinptr = keyoutptr;
}


int initial_sys_keywaiting()
{
    int c = term_getchar();
#if DEBUG
    if (c == EOF);
    else if (c < 0x20) LOG("getch %#o '^%c'\n", c, c + '@');
    else if (c >= 0x7f) LOG("getch %#o %#x\n", c, c);
    else LOG("getch %#o '%c'\n", c, c);
#endif
    if (c !=  - 1)
    {   switch(c)
        {
/*
 * Here I map some special characters that curses knows about onto
 * commands that this program is aware of. I suspect that I should
 * process a lot mpre of the curses key-codes here since otherwise
 * thay will end up as sort of junk.
 */

case ctrl('U'):    interrupt = 1;
          break;

#ifdef __WIN32
/*
 * I will need to re-map Windows keys... 0x100 is ALT and 0x200 is for
 * one of these specials.
 */
case 0x200 + TERM_LEFT:
        c = ctrl('S');
        break;
case 0x200 + TERM_RIGHT:
        c = ctrl('D');
        break;
case 0x200 + TERM_UP:
        c = ctrl('E');
        break;
case 0x200 + TERM_DOWN:
        c = ctrl('X');
        break;
case 0x200 + TERM_HOME:
        c = ctrl('R');
        break;
case 0x200 + TERM_END:
        c = ctrl('C');
        break;
case 0x200 + TERM_PRIOR:
        c = ctrl('R');
        break;
case 0x200 + TERM_NEXT:
        c = ctrl('C');
        break;
case 0x200 + TERM_BACK:
        c = 0x7f;
        break;
case 0x200 + TERM_DELETE:
        c = ctrl('G');
        break;
case 0x200 + TERM_INSERT:
        c = ctrl('V');
        break;

#else
case KEY_BACKSPACE:    c = 0x7F;
          break;

case KEY_IC:    c = ctrl('V');
          break;

case KEY_DC:    c = ctrl('G');
          break;

case KEY_HOME:    c = 'R';
          break;

case KEY_END:    c = 'C';
          break;

case KEY_PPAGE:    c = ctrl('R');
          break;

case KEY_NPAGE:    c = ctrl('C');
          break;

case KEY_UP:    c = ctrl('E');
          break;

case KEY_LEFT:    c = ctrl('S');
          break;

case KEY_RIGHT:    c = ctrl('D');
          break;

case KEY_DOWN:    c = ctrl('X');
          break;

case KEY_SUSPEND: c = ctrl('Z');
          break;
#endif

default:    break;
        };
#ifndef __WIN32
        if (c >= KEY_MIN && c <= KEY_MAX) return keyinptr != keyoutptr;
#endif
        TEXTPUT(keybuf, keyinptr, c);
        keyinptr = (keyinptr + 1) & ((32) - 1);
      }
    return keyinptr != keyoutptr;
}


int initial_sys_keywait(int t)
{
    int i;
    for (i = 0; i <= t / 5; i++)
    {   if ((*sys_keywaiting)()) return 1;
        sys_sleep(1);
    }
    return 0;
}


/*
 * Note that I use binary IO even on Windows. I MAY review that sometime, but
 * at present it will mean that files end up with Unix-style line separation
 * rather than CR-LF.
 */

mode_t lastmode, sourcemode;

FILE *sys_findinput(int a)
{
  struct stat b;
  FILE *r;
  stat(B2F1(a), &b);
  lastmode = b.st_mode;
  r = ACNfopen(B2F1(a), "rb");
  if (r == NULL) lastmode = 0644;
  return r;
}


FILE *sys_findoutput(int a)
{
  return ACNfopen(B2F1(a), "wb");
}


int sys_filerdch()
{
    int c;
    /* Decode one UTF-8 character from Finput, discarding CRs (CRLF -> LF).
     * Returns a Unicode code point (EOF is -1).  A byte that does not
     * start a valid UTF-8 sequence is returned as a Latin-1 code point
     * (128-255), so old 8-bit files still load. */
    do c = getc(Finput);
       while (c == '\r');
    if (c == EOF || c < 0x80) return c;
    if (c >= 0xC2 && c <= 0xF4)
    {
        int need = (c >= 0xF0) ? 3 : (c >= 0xE0) ? 2 : 1;
        int cp = c & (need == 1 ? 0x1F : need == 2 ? 0x0F : 0x07);
        int i, b;
        for (i = 0; i < need; i++)
        {
            b = getc(Finput);
            if (b < 0x80 || b > 0xBF) { ungetc(b, Finput); return c; }
            cp = (cp << 6) | (b & 0x3F);
        }
        if ((need == 1 && cp < 0x80) || (need == 2 && cp < 0x800) ||
            (need == 3 && cp < 0x10000) || cp > 0x10FFFF ||
            (cp >= 0xD800 && cp <= 0xDFFF)) return c;
        return cp;
    }
    return c;  /* lone continuation / 0xC0-0xC1 / 0xF5-0xFF: Latin-1 */
}


/*
 * This is only used to convert command line arguments into BCPL strings,
 * and it seems plausible to me that I cam keep them as C strings soon.
 */
int C2B(char *s)
{
    int n = strlen(s);
    int m1 = getvec((n+4)/4);
    unsigned char *m = (unsigned char *)&Pling(m1);
    if (m1 == 0)
    {   fprintf(stderr, "Ran out of memory\n");
        exit(1);
    }
    *m = n;
    memcpy(m+1, s, n);
    return m1;
}

int casecomp(char *a, char *b)
{
/* true if the two strings match, ignoring case */
    while (*a != 0 && *b != 0)
    {   if (tolower(*a) != tolower(*b)) return 0; /* they differ */
        a++;
        b++;
    }
    return (*a == *b);
}

void start()
{
  {
    int badargs = 0;
    int v0 = getvec(32);  /* keybuf: one word per key, for Unicode */
    int v1 = getvec((100) / 4);
    int v2 = getvec(160);  /* linmap: one word per screen column */
    int v3 = getvec(6 * 200);
    int v4 = getvec(250 / 4);
    int v4b = getvec(250 / 4);
    int v5 = getvec(((79) + 1) / 4);
    int vq1 = getvec(80 / 4);
    int vq2 = getvec(80 / 4);
    int vq3 = getvec(80 / 4);
    int vq4 = getvec(80 / 4);
    int vq5 = getvec(80 / 4);
    int vtextbuf = getvec(1000);
    int vtextsize;
    int v6 = getvec(5000);
    int v7 = getvec(100);
    int initstring = getvec(100 / 4);

    int filename;
    int args = 0;
    {   int i;
        int *v = (int *)&Pling(v7);
        for (i=0; i<15; i++) v[i] = 0;
        for (i=1; i<Aargc; i++)
        {   char *a = Aargv[i];
            if (casecomp(a, "--to") ||
                casecomp(a, "-o"))
            {   if (++i >= Aargc)
                {   args = 0;
                    break;
                }
                v[1] = C2B(Aargv[i]);
            }
            else if (casecomp(a, "-0")) v[2] = 1;
            else if (casecomp(a, "-1")) v[3] = 1;
            else if (casecomp(a, "-2")) v[4] = 1;
            else if (casecomp(a, "-3")) v[5] = 1;
            else if (casecomp(a, "--browse") ||
                     casecomp(a, "-b")) v[6] = 1;
/*          else if (casecomp(a, "--bbc")) v[7] = 1; */
            else if (casecomp(a, "--init"))
            {   if (++i >= Aargc)
                {   args = 0;
                    break;
                }
                v[8] = C2B(Aargv[i]);
            }
            else if (casecomp(a, "--noinit")) v[9] = 1;
            else if (casecomp(a, "--inits"))
            {   if (++i >= Aargc)
                {   args = 0;
                    break;
                }
                v[10] = C2B(Aargv[i]);
            }
            else if (casecomp(a, "--find") ||
                     casecomp(a, "-f"))
            {   if (++i >= Aargc)
                {   args = 0;
                    break;
                }
                v[11] = C2B(Aargv[i]);
            }
            else if (casecomp(a, "--line") ||
                     casecomp(a, "-l"))
            {   if (++i >= Aargc)
                {   args = 0;
                    break;
                }
                v[12] = C2B(Aargv[i]);
            }
/*          else if (casecomp(a, "--cifer")) v[13] = 1; */
            else if (casecomp(a, "--help") ||
                     casecomp(a, "-h"))
            {
fprintf(stderr, "wrs [options] filename\n");
fprintf(stderr, "Options:   -o, --to name    specify destination\n");
fprintf(stderr, "           -b, --browse     read-only mode\n");
fprintf(stderr, "           -l, --line n     go to line n\n");
fprintf(stderr, "           -f, --find txt   search for given text\n");
fprintf(stderr, "           --init file      specify init file\n");
fprintf(stderr, "           --noinit         do not use init file\n");
fprintf(stderr, "           --inits chars    obey those chars at startup\n");
fprintf(stderr, "           -0, -1, -2, -3   set initial help level\n");
fprintf(stderr, "           -h, --help       this message\n");
                exit(0);
            }
            else if (a[0] == '-')
            {   args = 0;       /* unrecognised, but starting with "-" */
                break;
            }
            else if (v[0] == 0) /* No source file yet */
            {   v[0] = C2B(a);
                args = 1;
            }
            else
            {   args = 0;       /* a second unwanted unkeyed arg */
                break;
            }
        }
    }

    outptr_vec = getvec(15);
    Pling(outptr_vec + 0) = outptr_vec + 4;
    Pling(outptr_vec + 2) = outptr_vec + 10;
    fprintf(stderr, "WORCESTAR 6.7, September 2007\n");
    if (v6 == 0)
    {   fprintf(stderr, "Not enough space.\n");
        exit(8);
    }
    /* vtextsize is now a count of 32-bit text cells (characters), one
     * word each -- not bytes as before.  Use half the heap for this
     * window's textspace, leaving the other half free for the second
     * textspace that a split screen (otherbuf->textspace) needs.
     * The do/while below then only ever has to shrink by a little if
     * the small allocations made above have eaten into the half. */
    vtextsize = memorytop / 2;
    do
    {   vtextsize = vtextsize - 1000;
        textspace = getvec(vtextsize + 5);
    } while (textspace == 0);
    if (vtextsize < 10000) {
        fprintf(stderr, "Only %d chars of textspace - need >= 10000\n", vtextsize);
        exit(8);
      }
    freevec(v6);
    otherbuf = (other *)malloc(sizeof(other));
    otherbuf->textspace = 0;
    otherbuf->textmax = 0;
    if (args == 0)
    {   fprintf(stderr, "Bad arguments in call to editor -\nThe name of the source file is all that is required\n");
        badargs = 1;
        goto exiting;
    }
    browse = Pling(v7 + 6) != 0;
    filename = getvec(256 / 4);
    formf(filename, 1, 255, C("%s"), Pling(v7 + 0));
    PUTBYTE(filename, 0, GETBYTE((Pling(v7 + 0)), 0));
    formf(vq1, 0, 79, C("%s"), Pling(v7 + 0));
    PUTBYTE(vq1, formptr, CH_LINE);
    splitallowed = 1;
    t_split = 0;
    processbufallowed = 0;
    twid = 0;
/*     if (processbufallowed) processbufallowed = inittwids(); */
    highlight_split = 1;
    t_ruler = 1;
    t_bracket = 1;
    helplevel = 2;
    if (Pling(v7 + 2) != 0) helplevel = 0;
    if (Pling(v7 + 3) != 0) helplevel = 1;
    if (Pling(v7 + 4) != 0) helplevel = 2;
    if (Pling(v7 + 5) != 0) helplevel = 3;
    narrow_screen_offset = 0;
    narrow_screen_before = 0;
    narrow_flip_char = 256;
    srcname_not_dstname = Pling(v7 + 1) != 0;
    random_files = 0;
    kosher_files = 1;
    tabbuf = v4b;
    os_call_char = -1;   /* Disable this capability    '@'; */
    log_dat = 0;
    if (Pling(v7 + 1) != 0)
       fprintf(stderr, "Editing from \"%s\" to \"%s\"\n",
                B2F1(Pling(v7 + 0)), B2F2(Pling(v7 + 1)));
    fprintf(stderr, "Entering editor with %d chars of textspace\n", vtextsize);
    qbuf_file = vq1;
    qbuf_find = vq2;
    PUTBYTE(qbuf_find, 0, CH_LINE);
    qbuf_repl = vq3;
    PUTBYTE(qbuf_repl, 0, CH_LINE);
    qbuf_opt = vq4;
    PUTBYTE(qbuf_opt, 0, CH_LINE);
    qbuf_line = vq5;
    PUTBYTE(qbuf_line, 0, CH_LINE);
    wspl(2000);
    keybuf = v0;
    keyinptr = 0;
    keyoutptr = 0;
    rulerbuf = v4;
    statusbuf = v5;
    sys_init(v1);
    screen_init(v2, v3);
    blcksize = 1024*1024; /* Even bigger, 2013: 65536; (made bigger by ACN, 2011. Was 8192); */
    process_inbuf = getvec(200 / 4);
    text_dbufinit(vtextbuf, 1000);
    formptr = 1;
    if (Pling(v7 + 10) != 0)
    {
      formf(initstring, 1, 100, C("%s"), Pling(v7 + 10));
    }
    else
    {
      if (Pling(v7 + 11) != 0)
      {
        formf(initstring, 1, 100, C("^QF%s^["), Pling(v7 + 11));
      }
      else
      {
        if (Pling(v7 + 12) != 0) formf(initstring, 1, 100, C("^QL%s^["), Pling(v7 + 12));
        }

    }

    PUTBYTE(initstring, 0, formptr - 1);
    if (text_init(filename, textspace, vtextsize, Pling(v7 + 1)))
    {
      {
        if (Pling(v7 + 1) != 0) {
            formf(source_filename, 1, 79, C("%s"), Pling(v7 + 1));
            PUTBYTE(source_filename, 0, GETBYTE((Pling(v7 + 1)), 0));
          }
        wsmain((( Pling(v7 + 9) == 0 ? C("~/.ws-init") : 0 )), Pling(v7 + 8), initstring);
      }
    }
    else
    {
      freevec(filename);
    }

    freevec(process_inbuf);
    scr_finish();

exiting:    wspl(4);
    if (!(badargs)) {
        sys_finish();
      }
    freevec(outptr_vec);
    free(otherbuf);
    freevec(textspace);
    freevec(vtextbuf);
    freevec(vq1);
    freevec(vq2);
    freevec(vq3);
    freevec(vq4);
    freevec(vq5);
    freevec(v0);
    freevec(v1);
    freevec(v2);
    freevec(v3);
    freevec(v4);
    freevec(v4b);
    freevec(v5);
    freevec(v7);
    freevec(initstring);
  }
}


int process_dstname()
{
  return C("[Process Buffer]");
}


int uppercase(int c)
{
if (c >= 'a' && c <= 'z') {   return (c + ('A' - 'a'));} else {   return c;};
}


int sysrand_read(FILE *scb, int wad, int bad, int blckno)
{
    /* bad is now a cell offset into wad; spill blocks hold 4-byte cells. */
    int answ = 0;
    fseek(scb, (long)blckno * blcksize * (long)sizeof(uint32_t), SEEK_SET);
    while (answ < blcksize)
    {
        uint32_t cell;
        if (fread(&cell, sizeof(cell), 1, scb) != 1) break;
        TEXTPUT(wad, bad + answ, cell);
        answ = answ + 1;
    }
    return answ;
}


void sysrand_write(FILE *scb, int wad, int bad, int blckno, int len)
{
    /* bad is now a cell offset into wad; len is a number of cells. */
    int v = Pling(outptr_vec + 0);
    int bytes = len * (int)sizeof(uint32_t);
    Pling(v + 0) = (blckno >> 3);
    Pling(v + 1) = (blckno << 13) & 0xFFFF;
    fseek(scb, (long)blckno * blcksize * (long)sizeof(uint32_t), SEEK_SET);
    {
        int i;
        for (i = 0; i <= len - 1; i++)
            fwrite(&TEXTGET(wad, bad + i), sizeof(uint32_t), 1, scb);
    }
    Pling(v + 1) = Pling(v + 1) + ((bytes) & 0xFFFF);
    Pling(v + 0) = Pling(v + 0) + ((bytes >> 16) & 0xFFFF);
    if ((Pling(v + 1) & 0xFFFF) < ((blckno << 13) & 0xFFFF)) {
        Pling(v + 1) = Pling(v + 1) & 0xFFFF;
        Pling(v + 0) = Pling(v + 0) + 1;
      }
    Pling(outptr_vec + 1) = bytes - len;
}


int sys_renameobj(char *fromfile, char *tofile)
{
    FILE *out, *ren;
    ren = ACNfopen(fromfile, "rb");
    if (ren == NULL) return 0;
    fclose(ren);
    ACNremove(tofile);
    if (ACNrename(fromfile, tofile) == 0) return 0;
#ifdef DEBUG
    LOG("Need to copy%s to %s\n", fromfile, tofile);
#endif
    message0(C("  (unable to rename file, attempting copy)\n"));
    out = ACNfopen(tofile, "wb");
    if (out == NULL) return 1;
    ren = ACNfopen(fromfile, "rb");
    if (ren != NULL)
    {   message0(C("  (transferring)\n"));
        do
        {   int ch = getc(ren);
            if (ch == EOF) break;
            putc(ch, out);
        } while (1);
        message0(C("  (done)\n"));
        fclose(ren);
    }
    fclose(out);
    return 0;
}


void sysrand_end(int name, int ty)
{
/*
 * ty = 1 if the file is to be saved
 * ty = 2 if I am discarding any edit, in which case I had better
 *        delete the temporary file.
 */
    int answ;
    if (scb_src != NULL) fclose(scb_src);
    if (scb_dst == NULL) return;
    fclose(scb_dst);
    if (ty != 1)  /* discarding the edit, so remove temp file */
    {   ACNremove(B2F1(name_dst));
        return;
    }
    if (scb_src != 0)
    {   char *sname = B2F1(name);
        checkresult(snprintf(stringbuf2, 255, "%s.bak", (sname==NULL?"backup":sname)), 255, __LINE__);
// Here I set up a chain of backups
// f.bak f.bak.1 f.bak.2 f.bak.3 f.bak.4 f.bak.5
// so that if necessary I can go back several steps.
        for (int i=5; i!=0; i--) // 5, 4, 3, 2, 1
        {   char stringbuf3[256];
            char stringbuf4[256];
            checkresult(snprintf(stringbuf4, 255, "%s.%d", stringbuf2, i), 255, __LINE__);
            if (i==1) checkresult(snprintf(stringbuf3, 255, "%s", stringbuf2), 255, __LINE__);
            else checkresult(snprintf(stringbuf3, 255, "%s.%d", stringbuf2, i-1), 255, __LINE__);
            sys_renameobj(stringbuf3, stringbuf4);
        }
        answ = sys_renameobj(sname, stringbuf2);
        if (answ != 0 && !srcname_not_dstname)
            error2(C("Unable to rename old version of \"%s\" as \"%s.bak\""),
                   name, name);
    }
    answ = sys_renameobj(B2F1(name_dst), B2F2(name));
    if (answ != 0)
    {   error1(C("Unable to rename temporary work file as \"%s\""), name);
        error1(C("The result of your edit is in file \"%s\""), name_dst);
        killmarkers();
        initialise_toggles();
    }
    chmod(B2F1(name), sourcemode);
}


void new_narrow_offset()
{
    if (xmax >= 79) return;
    narrow_screen_offset = ( narrow_screen_offset == 0 ? 41 : 0 );
    scr_redraw();
}

static int tmpcounter = 0;

char tmpbuffer[256];

char *my_tmpnam(unsigned char *src)
{
    FILE *f;
    for (;;)
    {   checkresult(snprintf(tmpbuffer, 255, "%.*s.tmp%x", *src, src+1, tmpcounter++), 255, __LINE__);
        f = ACNfopen(tmpbuffer, "r");
        if (f == NULL) break;
        fclose(f);
    }
    return tmpbuffer;
}

int text_init(int sourcename, int space, int size, int destname)
{
    scb_src_ptr = 0;
    scb_src = sys_findinput(sourcename);
    sourcemode = lastmode;
    source_filename = sourcename;
    if (scb_src == 0) scb_src_ptr =  - 1;
    name_dst = getvec(80 / 4);
    {   char *t = my_tmpnam(destname ? B2C(destname) : B2C(sourcename));
        LOG("temp name = %s\n", t);
        int n = strlen(t);
        *B2C(name_dst) = (unsigned char)n;
        memcpy(1+B2C(name_dst), t, n);
    }
    scb_dst = sys_findoutput(name_dst);
    if (scb_dst == 0) {
        error1(C("Failed to open file \'%s\'"), name_dst);
        return 0;
      }
    scb_dst_ptr = 0;
    textspace = space;
    { textmax = size;
    textend = size;
    textcur = size; } ;
    { textstart = 4;
    textsp = 4; } ;
    TEXTPUT(textspace, (textstart - 1), CH_BOF);
    TEXTPUT(textspace, textend, CH_EOF);
    text_update_info = 15;
    old_text_top_vis_line =  - 1;
    { fileline = 0;
    filecol = 0; } ;
    textcur = textend;
    nextline(textcur);
    return 1;
}


void text_dbufinit(int dspace, int dsize)
{
    delbuf = dspace;
    delhd = 0;
    deltl = 0;
    delsize = dsize;
}


/* Write the whole edited text as UTF-8, decoding the internal 4-byte-cell
 * spill blocks (scb_dst, blocks 0..scb_dst_ptr-1) plus the final in-memory
 * range textstart..textsp-1.  The new file is pointed at by name_dst so
 * sysrand_end() renames it over the original. */
static void text_save_utf8(void)
{
    char utf8name[256];
    FILE *out;
    int bno, i;
    checkresult(snprintf(utf8name, 255, "%s.u8", B2F1(name_dst)), 255, __LINE__);
    if (strlen(utf8name) >= 80) return;
    out = ACNfopen(utf8name, "wb");
    if (out == NULL) return;
    for (bno = 0; bno < scb_dst_ptr; bno++)
    {
        fseek(scb_dst, (long)bno * blcksize * (long)sizeof(uint32_t), SEEK_SET);
        for (i = 0; i < blcksize; i++)
        {
            uint32_t cell;
            if (fread(&cell, sizeof(cell), 1, scb_dst) != 1) break;
            write_text_cell_utf8(out, (int)cell);
        }
    }
    for (i = textstart; i < textsp; i++)
        write_text_cell_utf8(out, TEXTGET(textspace, i));
    fclose(out);
    *B2C(name_dst) = (unsigned char)strlen(utf8name);
    memcpy(1 + B2C(name_dst), utf8name, strlen(utf8name));
}

void text_finish(int filename, int ty)
{
    int p;
    if (ty == 1) {
        if (folded_block != 0) block_unfold();
        do
        {
          {
            p = fileline;
            cur_down();
          }
        } while (!(p == fileline));
        while (textcur != textend)
        {
          {
            TEXTPUT(textspace, textsp, TEXTGET(textspace, textcur));
            textsp = textsp + 1;
            textcur = textcur + 1;
          }
        }
        text_save_utf8();
      }
    sysrand_end(filename, ty);
}


void ensure(int space)
{
  if (textcur - textsp < space)
  { if (textsp - textstart > 2 * blcksize)
    {
      sysrand_write(scb_dst, textspace, textstart, scb_dst_ptr, blcksize);
      scb_dst_ptr = scb_dst_ptr + 1;
      {
        int i;
        for (i = textstart; i <= textcur - (blcksize + 1); i++)
        TEXTPUT(textspace, i, TEXTGET(textspace, (i + blcksize)));
      }
      textsp = textsp - blcksize;
    }
    else err(15, textend - textcur);
  }
}

int nextline(int l)
{
    int linejolt = 0;
    int nextn = _valof1(&l, &linejolt, &nextn);
    if (textend - nextn < 100 && (scb_src_ptr !=  - 1)) {
        int answ;
        linejolt = 4;
        if (textcur - textsp < blcksize + 100) {
            linejolt = linejolt | 2;
            if (textsp - textstart < blcksize) err(1, textsp - textstart);
            sysrand_write(scb_dst, textspace, textstart, scb_dst_ptr, blcksize);
            scb_dst_ptr = scb_dst_ptr + 1;
            {
              int i;
              for (i = textstart + blcksize; i <= textsp - 1; i++)
              TEXTPUT(textspace, (i - blcksize), TEXTGET(textspace, i));
            }
            textsp = textsp - blcksize;
          }
        {
          int i;
          for (i = textcur; i <= textend - 1; i++)
          TEXTPUT(textspace, (i - blcksize), TEXTGET(textspace, i));
        }
        textcur = textcur - blcksize;
        {
          FILE *inp = Finput;
          answ = 0;
          Finput = scb_src;
          {
            int i;
            for (i = 1; i <= blcksize; i++)
            {
              int c = sys_filerdch();        /* UTF-8 decoded code point */
              if (c == ( - 1)) break;
              TEXTPUT(textspace, (textend + answ - blcksize), c);
              answ = answ + 1;
            }
          }
          Finput = inp;
          scb_src_ptr = scb_src_ptr + 1;
          if (answ != blcksize) {
              scb_src_ptr =  - 1;
              {
                int i;
                for (i = textend - 1; i >= textcur + (blcksize - answ); i = i +  - 1)
                TEXTPUT(textspace, i, TEXTGET(textspace, (i - (blcksize - answ))));
              }
            }
          textcur = textcur + blcksize - answ;
        }
      }
    return ( linejolt == 0 ? nextn :  - linejolt );
}


void err(int n, int nn)
{
    error6(C("Text internal #%n(%n) sp=%n cur=%n, srcptr=%n dstptr=%n"), n, nn, textsp, textcur, scb_src_ptr, scb_dst_ptr);
    error0(C("Have you got absurdly long (ie > 500 characters) lines in your file?"));
}


int _valof1(int *arg0, int *arg1, int *arg2)
{
    int l = *arg0;
    int linejolt = *arg1;
    int nextn = *arg2;
    at_text_end = 0;
    while (1)
    {
        int c = TEXTGET(textspace, l);
        if (l == textend)
        {   at_text_end = 1;
            *arg0 = l;
            *arg1 = linejolt;
            *arg2 = nextn;
            return l;
        }
        l = l + 1;
        if (c == CH_LINE || c >= CH_LINEEND)
        {   *arg0 = l;
            *arg1 = linejolt;
            *arg2 = nextn;
            return l;
        }
    }
}

int prevline(int l)
{
    int linejolt = 0;
    int prev;
    prev = _valof2(&l, &linejolt, &prev);
    if (prev == textstart && scb_dst_ptr != 0) {
        return  - 1;
      }
    return ( linejolt == 0 ? prev :  - linejolt );
}


int _valof2(int *arg0, int *arg1, int *arg2)
{
    int l = *arg0;
    int linejolt = *arg1;
    int prev = *arg2;
  {
    int c;
    if (l == textstart) {
        *arg0 = l;
        *arg1 = linejolt;
        *arg2 = prev;
        return l;
      }
    l = l - 1;
    while (1)
    {
      {
        if (l == textstart) {
            *arg0 = l;
            *arg1 = linejolt;
            *arg2 = prev;
            return l;
          }
        l = l - 1;
        c = TEXTGET(textspace, l);
        if (c == CH_LINE || c >= CH_LINEEND) {
            *arg0 = l;
            *arg1 = linejolt;
            *arg2 = prev;
            return l + 1;
          }
        }
    }
    ;
  }
  *arg0 = l;
  *arg1 = linejolt;
  *arg2 = prev;
}

void textpush(int c)
{
  {
    int n = delhd + 1;
    if (n == delsize) n = 0;
    if (n == deltl) {
        deltl = deltl + 1;
        if (deltl == delsize) deltl = 0;
        }
    TEXTPUT(delbuf, delhd, c);
    delhd = n;
  }
}


int textpop(int single)
{
  {
    int c = 0;
    int any_ch_line = 0;
    while (c == 0)
    {
      c = textpop1();
    }
    ;
    if (c ==  - 1) return 0;
    if (single)
    {
      textpush(0);
    }
    else
    {
      while (c != 0)
      {
        {
          if (c ==  - 1) {
              c = 0;
              break;
            }
          if (c == CH_LINE) any_ch_line = 1;
          c = textpop1();
        }
      }
      ;
    }

    return ( any_ch_line ? CH_LINE : c );
  }
}


int textpop1()
{
  {
    int n = delhd;
    int backwards = 0;
    int c;
    if (n == deltl) {
        rptstop = 1;
        return  - 1;
      }
    if (n == 0) n = delsize;
    n = n - 1;
    c = (int)TEXTGET(delbuf, n);
    delhd = n;
    if (c == 0) return c;
    if (c < 0) {          /* top bit (0x80000000) = inserted backwards */
        c = c & 0x7fffffff;
        backwards = 1;
      }
    cur_inschar(c);
    if (!(backwards)) cur_right();
    return c;
  }
}


void textditto()
{
  {
    int p = prevline(textsp);
    if (fileline == 0) {
        rptstop = 1;
        return;
      }
    if (p < 0) p = prevline(textsp);
    if (p < 0) err(15, p);
    if (filecol >= textsp - p) return;
    if (t_insertmode)
    {
      cur_inschar(TEXTGET(textspace, (p + filecol)));
    }
    else
    {
      cur_replacechar(TEXTGET(textspace, (p + filecol)));
    }

  }
}


void cant_rewind(int last_dead_line)
{
  {
    lines_rolled_past = lines_rolled_past + last_dead_line;
    fileline = fileline - (1 + last_dead_line);
    error0(C("Top of memory file buffer - cannot rewind further"));
    {
      int i;
      for (i = 0; i <= (17) - 1; i++)
      if (Pling(marker_y + i) >= 0 && (!(Pling(marker_alternate + i)))) {
          Pling(marker_x + i) = 0;
          Pling(marker_y + i) = Pling(marker_y + i) - (1 + last_dead_line);
          if (Pling(marker_y + i) < 0) Pling(marker_y + i) = 0;
          }
      }
  }
}


void cur_up()
{
  if (textsp == textstart && scb_dst_ptr == 0)
  {
    rptstop = 1;
  }
  else
  {
    {
      int sp = textsp;
      int cur = textcur;
      int tsp = prevline(textsp);
      if (tsp < 0) {
          if (!(random_files)) {
              cant_rewind(fileline - 1);
              text_update_info = text_update_info | 7;
              return;
            }
          text_update_info = text_update_info | ( - tsp);
          sp = textsp;
          cur = textcur;
          tsp = prevline(textsp);
          if (sp == tsp) return;
          if (tsp < 0) err(7, tsp);
          }
      textsp = tsp;
      do
      {
        {
          textcur = textcur - 1;
          sp = sp - 1;
          TEXTPUT(textspace, textcur, TEXTGET(textspace, sp));
        }
      } while (!(sp == textsp));
      if ((cur - textcur) - 1 < filecol) filecol = (cur - textcur) - 1;
      fileline = fileline - 1;
      text_update_info = text_update_info | 5;
    }
  }

}


void cur_down()
{
  {
    int sp = nextline(textcur + filecol);
    int ate = at_text_end;
    int sp2 = nextline(sp);
    if (sp < 0) err(7, sp);
    if (sp2 < 0) {
        text_update_info = text_update_info | ( - sp2);
        sp = nextline(textcur + filecol);
        if (sp < 0) err(6, sp);
        ate = at_text_end;
        sp2 = nextline(sp);
        if (sp2 < 0) err(8, sp2);
        }
    if (ate)
    {
      rptstop = 1;
    }
    else
    {
      {
        do
        {
          {
            TEXTPUT(textspace, textsp, TEXTGET(textspace, textcur));
            textsp = textsp + 1;
            textcur = textcur + 1;
          }
        } while (!(sp == textcur));
        TEXTPUT(textspace, textsp, CH_EOF);
        sp = sp2 - sp;
        if (sp > 0 && (!(at_text_end))) sp = sp - 1;
        if (sp < filecol) filecol = sp;
        fileline = fileline + 1;
        text_update_info = text_update_info | 3;
      }
    }

  }
}


void cur_left()
{
  if (filecol != 0)
  {
    filecol = filecol - 1;
  }
  else
  {
    {
      filecol = 9999;
      cur_up();
      if (filecol == 9999) filecol = 0;
      }
  }

}


void cur_right()
{
  {
    int c = TEXTGET(textspace, (textcur + filecol));
    if (textcur + filecol == textend)
    {
      rptstop = 1;
    }
    else
    {
      if (c == CH_LINE || c >= CH_LINEEND)
      {
        {
          filecol = 0;
          cur_down();
        }
      }
      else
      {
        filecol = filecol + 1;
      }

    }

  }
}


void cur_inschar(int c)
{
    int col = filecol;
    int cur;
    int lin = c == CH_LINE || c >= CH_LINEEND;
    if (browse)
    {   rptstop = 1;
        error0(C("Cannot edit text in BROWSE mode"));
        return;
    }
    ensure(4);
    updated = 1;
    if (lin) text_update_info = text_update_info | 5;
    if ((Pling(marker_y + 10) == fileline || Pling(marker_y + 11) == fileline) && (!(Pling(marker_hidden + 10))) && (!(Pling(marker_hidden + 11))) && t_column) text_update_info = text_update_info | 7;
    textcur = textcur - 1;
    cur = textcur;
    while (col != 0)
    {   TEXTPUT(textspace, cur, TEXTGET(textspace, (cur + 1)));
        cur = cur + 1;
        col = col - 1;
    }
    if (lin)
    {   int i;
        for (i = 0; i <= (17) - 1; i++)
        { if (Pling(marker_y + i) < fileline || Pling(marker_alternate + i)) continue;
          if (Pling(marker_y + i) == fileline)
          { if (Pling(marker_x + i) > filecol)
              Pling(marker_x + i) = Pling(marker_x + i) - filecol;
            else continue;
          }
          Pling(marker_y + i) = Pling(marker_y + i) + 1;
          text_update_info = text_update_info | 4;
        }
    }
    else
    {   int i;
        for (i = 0; i <= (17) - 1; i++)
        {   if (Pling(marker_y + i) == fileline &&
                Pling(marker_x + i) > filecol &&
                (!(Pling(marker_alternate + i))))
               Pling(marker_x + i) = Pling(marker_x + i) + 1;
        }
    }
    TEXTPUT(textspace, (textcur + filecol), c);
}


void cur_delchar()
{
  if (textcur + filecol != textend)
  {   int col = filecol + textcur;
      int c = TEXTGET(textspace, col);
      int lin = c == CH_LINE || c >= CH_LINEEND;
      if (browse)
      {   rptstop = 1;
          error0(C("Cannot edit text in BROWSE mode"));
          return;
      }
      updated = 1;
      if ((Pling(marker_y + 10) == fileline || Pling(marker_y + 11) == fileline) && (!(Pling(marker_hidden + 10))) && (!(Pling(marker_hidden + 11))) && t_column) text_update_info = text_update_info | 7;
      while (col != textcur)
      {   TEXTPUT(textspace, col, TEXTGET(textspace, (col - 1)));
          col = col - 1;
      }
      if (c < CH_LINEEND) textpush(c);
      textcur = textcur + 1;
      if (lin) nextline(textcur + filecol);
      if (lin)
      {   int i;
          for (i = 0; i <= (17) - 1; i++)
          {
            if (Pling(marker_y + i) <= fileline || Pling(marker_alternate + i)) continue;
            Pling(marker_y + i) = Pling(marker_y + i) - 1;
            if (Pling(marker_y + i) == fileline) Pling(marker_x + i) = Pling(marker_x + i) + filecol;
          }
      }
      else
      {   int i;
          for (i = 0; i <= (17) - 1; i++)
             if (Pling(marker_y + i) == fileline &&
                 Pling(marker_x + i) > filecol &&
                 (!(Pling(marker_alternate + i))))
                 Pling(marker_x + i) = Pling(marker_x + i) - 1;
      }
      if (lin) text_update_info = text_update_info | 5;
  }
}


void cur_delchar_backwards()
{
    int prev_delhd = delhd;
    int c;
    cur_delchar();
    if (prev_delhd == delhd) return;
    c = (int)TEXTGET(delbuf, prev_delhd);
    if (c < 0) c = ' ';   /* already flagged backwards: keep as space */
    TEXTPUT(delbuf, prev_delhd, c | (int)0x80000000);
}


void cur_replacechar(int c)
{
    int ch = TEXTGET(textspace, (textcur + filecol));
    if (browse)
    {   rptstop = 1;
        error0(C("Cannot edit text in BROWSE mode"));
        return;
    }
    updated = 1;
    if (ch == CH_LINE || ch >= CH_LINEEND)
        cur_inschar(c);
    else textpush(ch);
    TEXTPUT(textspace, (textcur + filecol), c);
}


void text_update()
{
    int discjolt = 0;

rewind_restart:
    if (fileline < text_top_vis_line)
    {   text_top_vis_line = fileline;
        text_top_vis_line = text_top_vis_line - (text_bot_scr_line - text_top_scr_line) / 2;
        if (text_top_vis_line < 0) text_top_vis_line = 0;
        text_update_info = text_update_info | 7;
    }
    if (fileline >= text_top_vis_line + (text_bot_scr_line - text_top_scr_line)) {
        text_top_vis_line = fileline - ((text_bot_scr_line - text_top_scr_line) - 1) / 2;
        text_update_info = text_update_info | 7;
      }
    if (text_top_vis_line < 0) text_top_vis_line = 0;
    if (old_text_top_vis_line != text_top_vis_line) text_update_info = text_update_info | 7;

start_again:    old_text_top_vis_line = text_top_vis_line;
    {
      int curlin = (fileline - text_top_vis_line) + text_top_scr_line;
      int t = nextline(textcur);
      int lin = fileline;
      int savec = curlin - 1;
      if (t < 0) {
          text_update_info = text_update_info | ( - t);
          if (discjolt) err(10, 0);
          discjolt = 1;
          goto start_again;
        }
      text_updateline(curlin, textspace, textcur, t, fileline);
      if ((text_update_info & 4) != 0) {
          curlin = curlin + 1;
          lin = lin + 1;
          while (curlin <= text_bot_scr_line)
          {
            {
              int nt = nextline(t);
              if ((curlin & 3) == 0) if ((*sys_keywaiting)()) return;
                if (nt < 0) {
                  text_update_info = text_update_info | ( - t);
                  if (discjolt) err(11, 0);
                  discjolt = 1;
                  goto start_again;
                }
              if (t == nt && text_bot_scr_line - curlin > 3 && text_top_vis_line > 0) {
                  text_top_vis_line = text_top_vis_line - (text_bot_scr_line - (curlin + 1));
                  if (text_top_vis_line < 0) text_top_vis_line = 0;
                  text_update_info = text_update_info | 7;
                  goto start_again;
                }
              text_updateline(curlin, textspace, t, nt, lin);
              lin = lin + 1;
              curlin = curlin + 1;
              t = nt;
            }
          }
          ;
          text_update_info = text_update_info & (~4);
        }
      if ((text_update_info & 2) != 0) {
          lin = fileline - 1;
          t = textsp;
          while (savec >= text_top_scr_line)
          {
            {
              int nt = prevline(t);
              if ((lin & 3) == 0) if ((*sys_keywaiting)()) return;
                if (nt < 0) {
                  text_update_info = text_update_info | ( - nt);
                  if (!(random_files)) {
                      cant_rewind(lin);
                      goto rewind_restart;
                    }
                  if (discjolt) err(12, 0);
                  discjolt = 1;
                  goto start_again;
                }
              text_updateline(savec, textspace, (( lin < 0 ? nt - 1 : nt )), t, (( lin < 0 ? ( - 4) : lin )));
              lin = lin - 1;
              savec = savec - 1;
              t = nt;
            }
          }
          ;
        }
      text_update_info = text_update_info & (~2);
    }
    if ((text_update_info & 8) != 0 && t_ruler) {
        int p = 0;
        text_updateline(ruler_scr_line, rulerbuf, 0, p, ( - 3));
      }
    text_update_info = 0;
}


void text_updateline(int scrline, int wad, int pos, int next, int xtype)
{
    if (scrline < cmd_curline) return;
    scr_updateline(scrline, wad, pos, xtype);
}


void text_delline()
{
    int c;
    int len;
    if (browse) {
        rptstop = 1;
        error0(C("You are in BROWSE mode - text may not be altered"));
        return;
      }
    updated = 1;
    textpush(0);
    while (filecol != 0)
    {
      {
        cur_left();
        cur_delchar();
      }
    }
    ;
    cur_endofline();
    len = filecol;
    c = TEXTGET(textspace, (textcur + filecol));
    if (c == CH_EOF) len = len - 1;
    filecol = 0;
    {
      int i;
      for (i = 0; i <= len; i++)
      cur_delchar_backwards();
    }
    textpush(0);
}


void cur_endofline()
{
    int n = nextline(textcur + filecol);
    if (n < 0)
    {   n = nextline(textcur + filecol);
        if (n < 0) err(16, n);
    }
    filecol = (( at_text_end ? n : n - 1 )) - textcur;
}


void cur_marker(int m)
{
    if (Pling(marker_y + m) < 0) error1(C("Marker %n not set - internal error"), m);
    if (Pling(marker_alternate + m)) {
        text_update();
        swapbufs();
      }
    cur_moveto(Pling(marker_y + m), Pling(marker_x + m), 0);
}


void text_forw_bra_search()
{
  {
    int lin = fileline;
    int place = textcur + filecol;
    int depth = 0;
    int ch;
    int last_line_begin = textcur;
    if (text_update_info != 0) return;
    do
    {
      {
        ch = TEXTGET(textspace, place);
        if (ch == CH_LINE || ch >= CH_LINEEND)
        {
            last_line_begin = place + 1;
            lin = lin + 1;
            if ((lin & 3) == 0 && (*sys_keywaiting)()) return;
        }
        else
        {
          if (lin > text_top_vis_line + (text_bot_scr_line - text_top_scr_line))
              return;
          else
          {
            if (place > textend) return;
            else
            {
              if (ch == ')')
              {
                {
                  if (depth > 0) depth = depth - 1;
                  else
                  {
                      Pling(marker_x + 12) = place - last_line_begin;
                      Pling(marker_y + 12) = lin;
                      Pling(marker_alternate + 12) = 0;
                      text_update_info = text_update_info | 5;
                      return;
                  }

                }
              }
              else
              {
                if (ch == '(') depth = depth + 1;
              }
            }
          }
        }
        place = place + 1;
      }
    } while (1);
  }
}


void text_back_bra_search()
{
  {
    int lin = fileline;
    int place = textcur + filecol;
    int depth = 0;
    int ch;
    int last_line_begin = textcur;
    if (text_update_info != 0) return;
    do
    {
      {
        if (place == textcur) place = textsp;
        place = place - 1;
        ch = TEXTGET(textspace, place);
        if (ch == CH_LINE || ch >= CH_LINEEND)
        {
          {
            lin = lin - 1;
            if ((lin & 3) == 0 && (*sys_keywaiting)()) return;
            }
        }
        else
        {
          if (lin < text_top_vis_line)
          {
            return;
          }
          else
          {
            if (place < textstart)
            {
              return;
            }
            else
            {
              if (ch == '(')
              {
                {
                  if (depth > 0)
                  {
                    depth = depth - 1;
                  }
                  else
                  {
                    {
                      last_line_begin = place;
                      Pling(marker_x + 12) = ( place >= textcur ? place - textcur : _valof3(&lin, &place, &depth, &ch, &last_line_begin) );
                      Pling(marker_y + 12) = lin;
                      Pling(marker_alternate + 12) = 0;
                      text_update_info = text_update_info | 3;
                      return;
                    }
                  }

                }
              }
              else
              {
                if (ch == ')') depth = depth + 1;
                }

            }

          }

        }

      }
    } while (1);
  }
}


int cur_moveto(int line, int col, int mes)
{
    int intcnt = 50;
    if (line < 0) line = 0;
    if (col < 0) col = 0;
    while (fileline > line)
    {   int prev = fileline;
        intcnt = intcnt - 1;
        if (intcnt == 0) {
            intcnt = 200;
            if (mes != 0) message0(mes);
            (*sys_keywaiting)();
            if (checkint()) return 1;
            }
        cur_up();
        if (fileline == prev) break;
    }
    do
    {   int prev = fileline;
        if (fileline >= line) break;
        intcnt = intcnt - 1;
        if (intcnt == 0) {
            intcnt = 200;
            if (mes != 0) message0(mes);
            (*sys_keywaiting)();
            if (checkint()) return 1;
            }
        cur_down();
        if (fileline == prev) break;
    } while (1);
    if (filecol < col) cur_endofline();
    while (filecol > col) cur_left();
    return 0;
}


int _valof3(int *arg0, int *arg1, int *arg2, int *arg3, int *arg4)
{
    int lin = *arg0;
    int place = *arg1;
    int depth = *arg2;
    int ch = *arg3;
    int last_line_begin = *arg4;
    int match_position = place;
    do
    {   ch = TEXTGET(textspace, place);
        if (ch == CH_LINE || ch >= CH_LINEEND || place < textstart)
        {   *arg0 = lin;
            *arg1 = place;
            *arg2 = depth;
            *arg3 = ch;
            *arg4 = last_line_begin;
            return match_position - (place + 1);
        }
        place = place - 1;
    } while (1);
    *arg0 = lin;
    *arg1 = place;
    *arg2 = depth;
    *arg3 = ch;
    *arg4 = last_line_begin;
}

void ws_os_call(int a)
{
    if (GETBYTE(a, 0) < 1) return;
    if (GETBYTE(a, 1) == os_call_char) {
        if (GETBYTE(a, 0) == 1)
        {   clean_screen();
            /* system("/bin/sh"); */
            fprintf(stderr, "I should not get here!\n");
            exit(1);
        }
        else
        {   int v = getvec((GETBYTE(a, 0) + 10) / 4);
            formf(v, 0, GETBYTE(a, 0), C("%s"), a);
            PUTBYTE(v, 0, formptr - 1);
            clean_screen();
            fprintf(stderr, "I should not get here!\n");
            exit(1);
            /* system(B2S1(v)); */
            freevec(v);
        }

/*        sys(Sys_screenmode, 1, 0); */
        fprintf(stderr, "Press any key to reenter the editor\n");
        (*sys_rdch)();
        scr_jumbled();
      }
}


void clean_screen()
{
  sys_finish();
}


int wspl(int heap)
{
  wspl_status = 1;
  return 0;
}

int wspl2(int heap, int arg)
{
  wspl_status = 1;
  return 0;
}


int main(int argc, char *argv[])
{
  init(argc, argv);
#define MEGA 1000000
  memory = (int *)malloc(1400*MEGA);
  if (memory == NULL)
  {  fprintf(stderr, "Insufficient memory\n");
     exit(1);
  }
  /* memorytop counts WORDS (int cells), not bytes: the heap holds
   * 1400*MEGA bytes, i.e. 1400*MEGA/sizeof(int) words.  Dividing by 4
   * here is essential -- omitting it overstates the heap fourfold and
   * getvec() would hand out addresses past the end of the malloc. */
  memorytop = 1400*MEGA / sizeof(int);
  start();
  return 0;
}

/* end of ws.c */
