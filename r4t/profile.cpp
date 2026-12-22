    logprint("now set up composites\n");
    for (size_t i=0; i<codepoints.html_count; i++)
    {   const char* name = codepoints.html_names[i];
        std::uint16_t c1 = codepoints.html_codes[i][0];
        std::uint16_t c2 = codepoints.html_codes[i][1];
        cchar_t cch;
        std::memset(&cch, 0, sizeof(cch));
        cch.chars[0] = c1;
        cch.chars[1] = c2;
        cch.ext_color = fg_white;
        cch.attr = 0;
        uint32_t c = lookup_composite(cch);
        user_names[name] = c;
        user_decode.insert(std::pair(c, name));
    }
    logprint("composites OK - next for .unicode\n");
    std::string profile_name = std::string(homedir).append("/.unicode");
    std::ifstream profile(profile_name);
    if (profile.is_open())
    {   logprint( "~/.unicode seems to exist\n");
        std::string rawline;
// The format supported here is simple:
//   A "#" introduces a comment and it plus the rest of the line will be
//   ignored. Blank lines are ignored.
//   Apart from that a line if of the general form
//       name c1 c2 ...
//   where "name" is either something that starts with an underscore or
//   letter and cntinues with underscores or alphanumerics, or it is
//   is enclosed in '"' marks and between the quotes one writes "\\" for
//   a single '\' and "\"" for an embedded '"'. No other use of '\' is
//   accepted.
//   The codepoint specifiers c1, c2 etc are each hex digits and the values
//   they represent must be at most 0x0010ffff and must not be in the range
//   used for surrogates. Or they can use the notation of a single character
//   enclosed in quote marks. There is no need to use esacpes here so
//   one could write """ to stand for the double-quote itself, but is
//   is anticipated that this will usually be used for exotic characters.
//   c1 must be the code for a normal (ie spacing) character. If there are
//   any codepoints shown beyond that they must all be for nonspacing
//   characters, typically combining diacriticals or similar decorations.
//   The total number of codepoints given must be such that when rendered
//   using wchar_t the length is at most 5. On systems such as Linux or
//   macOS where sizeof(wchar_t)=4 this means a total of 5. On Windows where
//   surrogates must be be used to encode values over 0xffff it is at least
//   2, but if everything falls with the basic multilingual plane up to
//   5 may be used.
//
//   The effect of a line is that "name" is recorded as being able to be
//   expanded to the codepoint or codepoint sequence give.
//   Example:
//        omega      03c9     # Simple greek letter.
//        Zcedilla   5a 0327  # Use combinng cedilla with "Z".
//        teapot     1fad6    # An emoji so you need a font that copes!
//        "$+"       a3       # a pound (currency) sign given the name $+.
//                            # for use if your keyboard does not support it.
//        special    "@"      # In place of '@' put any special char.    
        uint32_t codes[CCHARW_MAX];
        while (std::getline(profile, rawline))
        {   string32 line = L(rawline);
            cchar_t cc;
            std::memset(&cc, 0, sizeof(cc));
            int nchars = 0;
            skip_whitespace(line);
            if (line.length() == 0) continue;  // empty line
            string32 name;
            if (line[0] == '"')
            {   line.erase(0, 1);
                while (line.length() != 0 && line[0] != '"')
                {   int32_t ch = line[0];
                    if (ch == '\\')
                    {   line.erase(0, 1);
                        if (line.length() == 0) break;
                        ch = line[0];
                    }
                    name.push_back(ch);
                    line.erase(0, 1);
                }
                if (line.length() == 0 || line[0] != '"')
                {   moan("string not properly terminated",
                          rawline);
                    continue;
                }
                line.erase(0, 1);
            }
            else if (line[0] == '_' ||
                     (line[0] < 0x7f && std::isalpha(line[0])))
            {   while (line.length() != 0 &&
                       line[0] < 0x7f &&
                       (line[0] == '_' || std::isalnum(line[0])))
                {   name.push_back(line[0]);
                    line.erase(0, 1);
                    continue;
                }
            }
            else
            {   moan("ill-formed line", rawline);
                continue;
            }
            skip_whitespace(line);
            if (line.length() == 0)
            {   moan("no codepoints following a name", rawline);
                continue;
            }
            int32_t val = 0;
            int codesSoFar = 0;
            for (;;)
            {   int32_t ch = line[0];
                uint32_t code = 0;
                if (ch == '"')
                {   if (line.length() < 3 || line[2] != '"')
                    {   moan("badly specified codepoint", rawline);
                        break;
                    }
                    code = line[1];
                    if (code > 0x0010ffff ||
                        (code >= 0xd800 && code < 0xc000))
                    {   moan("Invalid character given for codepoint", rawline);
                        break;
                    }
                }
                else
                {   if (line[0] > 0x7f || !std::isxdigit(line[0]))
                    {   moan("hex number required", rawline);
                        break;
                    }
                    for (;;)
                    {   code = 16*code +
                               (('0' <= ch && ch <= '9') ? (ch - '0') :
                                ('a' <= ch && ch <= 'f') ? (ch - 'a' + 10) :
                                ('A' <= ch && ch <= 'F') ? (ch - 'A' + 10) :
                                (-16*code - 1U));
                        line.erase(0, 1);
                        if (line.length() == 0) break;
                        ch = line[0];
                        if (ch > 0x7f || !std::isxdigit(ch)) break;
                        if (code > 0x0010ffff) break;
                    }
                    if (code > 0x0010ffff ||
                        (code >= 0xd800 && code < 0xc000))
                    {   moan("Invalid hex value for codepoint", rawline);
                        break;
                    }
                }
                codes[codesSoFar++] = ch;
            }
            if (codesSoFar == 0)
            {   moan("invalid or missing codepoints in definition", rawline);
                continue;
            }
// Now codes holds the codepoint of sequence of same to be used.
            uint32_t ch;
            if (codesSoFar == 1) ch = codes[0];
            else
            {   cchar_t cch;
                std::memset(&cch, 0, sizeof(cch));
                size_t j = 0;
                for (size_t i=0; i<codesSoFar; i++)
                {   ch = codes[i];
                    if (j >= CCHARW_MAX)
                    {   moan("replacement uses too many bytes", rawline);
                        break;
                    }
                    if (ch <= 0xffff || sizeof(wchar_t)==4)
                        cch.chars[j++] = ch;
                    else
                    {   if (j+1 >= CCHARW_MAX)
                        {   moan("replacement uses too many bytes", rawline);
                            break;
                        }
                        ch -= 0x10000;
                        cch.chars[j++] = 0xd800 + (ch>>10);
                        cch.chars[j++] = 0xdc00 + (ch & 0x3ff);
                        cch.ext_color = fg_white;
                        cch.attr = 0;
                    }
                }
                ch = lookup_composite(cch);
            }
// I convert the name to utf-8 for the lookup table. This wiill mean I
// can support things like
//      "@" c1 c2 c3
// with @ being exotic.
            user_names[S(name)] = ch;
            user_decode.insert(std::pair(ch, S(name).c_str()));
        }
        profile.close();
    }
