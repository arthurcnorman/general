# Makefile for r4

# "r4" is a program editor modelled after (antique) wordstar but
# providing support for Unicode text including use of combining
# marks and discriticals.
# My name is Arthur and when slurred that turns into arfur and thus
# into r4. The resulting name is short and easy to type.

ifneq ($(CLANG),)
CXX=clang++ -std=c++23 -fconstexpr-steps=0 -fno-color-diagnostics 
pre=clang
else

ifneq ($(MINGW32),)

# There is an ugly issue for me here. On my WoA 

CXX=x86_64-w64-mingw32-g++ -std=c++23 -fconstexpr-ops-limit=10000000000 \
	-fdiagnostics-color=never
pre=win
else
# Otherwise use gcc
pre=gcc

CXX=g++ -std=c++23 -fconstexpr-ops-limit=10000000000 -fdiagnostics-color=never
endif
endif

ifneq ($(RELEASE),)
CXXFLAGS=-O3
post=
else
CXXFLAGS=-O0 -g -DDEBUG=1
post=-debug
endif

.PHONY:	all
all:	$(pre)-r4$(post)

# The distinction between SOURCES and LOOKUP is that SOURCES are the
# files with genuine code and that depends on r4.h. LOOKUP just sets up
# static data and does not depend on the internals of this program so
# it has no dependency on r4.h and that avoid need to rebuild it
# for changes there that do not impact it. The file "codepoints.cpp"
# uses *.names which provide tabulation of names for characters.
#
SOURCES =	r4.cpp uniconv.cpp keymap.cpp

LOOKUP =	codepoints.cpp

DATA =		adobe.names combining.names html.names my.names \
		tex.names unicode.names


OBJECTS=$(SOURCES:.cpp=.$(pre)$(post).o) $(LOOKUP:.cpp=.$(pre)$(post).o)
ASMFILES=$(SOURCES:.cpp=.s) $(LOOKUP:.cpp=.s)


$(pre)-r4$(post):	$(OBJECTS)
	$(CXX) $(CXXFLAGS) $(OBJECTS) -l ncursesw -o $(pre)-r4$(post)

$(pre)-testcode$(post):	testcode.cpp codepoints.$(pre)$(post).o
	$(CXX) $(CXXFLAGS) -O0 -g testcode.cpp codepoints.$(pre)$(post).o -o $(pre)-testcode$(post)

$(SOURCES:.cpp=.$(pre)$(post).o):	%.$(pre)$(post).o:	 %.cpp r4.h cuckoo.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(LOOKUP:.cpp=.$(pre)$(post).o):	%.$(pre)$(post).o:	 %.cpp $(DATA) cuckoo.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

# In a .s file I do not want debug tables etc.
$(SOURCES:.cpp=.s):	%.s:	 %.cpp r4.h cuckoo.h
	$(CXX) $(CXXFLAGS) -S -O3 -g0 -UDEBUG $< -o $@

$(LOOKUP:.cpp=.s):	%.s:	 %.cpp -UDEBUG $(DATA) cuckoo.h
	$(CXX) $(CXXFLAGS) -S -O3 -g0 $< -o $@

clean:
	rm -f *.$(pre)$(post).o *.exe r4 *.tgz *.bak* *.$(pre)$(post).old* *.tmp*


r4.tgz:	Makefile r4.h $(SOURCES) $(LOOKUP) $(DATA)
	tar cvfz r4.tgz Makefile r4.h $(SOURCES)

# end of Makefile



generated.cpp:	./generate
	./generate

./generate:	generate.cpp codepoints.$(pre)$(post).o
	$(CXX) $(CXXFLAGS) generate.cpp codepoints.$(pre)$(post).o -o generate

