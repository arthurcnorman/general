# Makefile for r4t

ifneq ($(CLANG),)
CXX=clang++ -std=c++23 -fconstexpr-steps=0 -fno-color-diagnostics 
pre=clang
else

ifneq ($(MINGW32),)

# There is an ugly issue for me here. On my WoA I can not make a WoA
# executable, and sometimes making x86_64 ones causes pain.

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
all:	$(pre)-r4t$(post)

# The distinction between SOURCES and LOOKUP is that SOURCES are the
# files with genuine code and that depends on r4t.h. LOOKUP just sets up
# static data and does not depend on the internals of this program so
# it has no dependency on r4t.h and that avoid need to rebuild it
# for changes there that do not impact it. The file "codepoints.cpp"
# uses *.names which provide tabulation of names for characters.
#
SOURCES =	r4t.cpp

LOOKUP =	codepoints.cpp

DATA =		adobe.names combining.names html.names my.names \
		tex.names unicode.names


OBJECTS=$(SOURCES:.cpp=.$(pre)$(post).o) $(LOOKUP:.cpp=.$(pre)$(post).o)
ASMFILES=$(SOURCES:.cpp=.s) $(LOOKUP:.cpp=.s)


$(pre)-r4t$(post):	$(OBJECTS)
	$(CXX) $(CXXFLAGS) $(OBJECTS) -lutil -o $(pre)-r4t$(post)
	ln -s -f $(pre)-r4t$(post) r4t

$(SOURCES:.cpp=.$(pre)$(post).o):	%.$(pre)$(post).o:	 %.cpp r4t.h cuckoo.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(LOOKUP:.cpp=.$(pre)$(post).o):	%.$(pre)$(post).o:	 %.cpp $(DATA) cuckoo.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

# In a .s file I do not want debug tables etc.
$(SOURCES:.cpp=.s):	%.s:	 %.cpp r4t.h cuckoo.h
	$(CXX) $(CXXFLAGS) -S -O3 -g0 -UDEBUG $< -o $@

$(LOOKUP:.cpp=.s):	%.s:	 %.cpp -UDEBUG $(DATA) cuckoo.h
	$(CXX) $(CXXFLAGS) -S -O3 -g0 $< -o $@

clean:
	rm -f *.$(pre)$(post).o *.exe r4t *.tgz *.bak* *.$(pre)$(post).old* *.tmp*


r4t.tgz:	Makefile r4t.h $(SOURCES) $(LOOKUP) $(DATA)
	tar cvfz r4t.tgz Makefile r4t.h $(SOURCES) $(LOOKUP) $(DATA)

# end of Makefile



generated.cpp:	./generate
	./generate

./generate:	generate.cpp codepoints.$(pre)$(post).o
	$(CXX) $(CXXFLAGS) generate.cpp codepoints.$(pre)$(post).o -o generate

