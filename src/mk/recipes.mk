# Generic recipes

# NOTE: := implies immediate expansion, = implies recursive expansion, and += depends on the initial expansion
DEPS =
CLEANS =

##############################################################################
# Generate dependency files

#DEPFLAGS ?= -MT $(@:.d=.o) -MMD -MP -MF $(@:.d=.Td)
DEPENDENCY.c ?= $(CC) $(CFLAGS) $(CPPFLAGS) -MM

# NOTE: $* indicates %, $< indicates the first input, $^ indicates all inputs, and $@ indicates the output
# NOTE: $$ indicates a single $ in the shell command to match the end of a line
%.d: %.c
	$(DEPENDENCY.c) $*.c > $*.Td || rm $*.Td
	@sed 's,\($(notdir $*)\)\.o[ :]*,$*.o $@ : ,g' $*.Td > $@
#	@sed -e 's/.*://' -e 's/\\$$//' < $*.Td | fmt -1 | \
#	  sed -e 's/^ *//' -e 's/$$/:/' >> $*.d
	@rm -f $*.Td
%.dpp: %.cpp
	$(DEPENDENCY.c) $*.cpp > $*.Tdpp || rm $*.Tdpp
	@sed 's,\($(notdir $*)\)\.o[ :]*,$*.opp $@ : ,g' $*.Tdpp > $@
#	@sed -e 's/.*://' -e 's/\\$$//' < $*.Tdpp | fmt -1 | \
#	  sed -e 's/^ *//' -e 's/$$/:/' >> $*.dpp
	@rm -f $*.Tdpp

# NOTE: .PRECIOUS prevents the dependency files from being deleted even if with failures
.PRECIOUS: %.d %.dpp

##############################################################################
# Preprocessing, compilation, and link macros

INCDIR = -I/usr/include
CPPFLAGS = $(INCDIR)
CPPFLAGS += $(EXTRA_CPPFLAGS)

# Compiler options for both compilation and linking
# NOTE: Use -g so that g++ will keep debug info for stacktrace
# NOTE: add -fsanitize=address if for memory access debugging
# NOTE: add -pg if using gprof for CPU profiling
CC := g++ -g

# Compiler options only for compilation
CFLAGS := -std=c++17 -O3 -Wall -Werror -march=native -fno-omit-frame-pointer
CFLAGS += $(EXTRA_CFLAGS)
CFLAGS_SHARED += $(CFLAGS) -fPIC

# Compiler options only for linking
LDOBJS =
LDDIR = -L/usr/lib/x86_64-linux-gnu
LDLIBS =
# Uncomment for link debugging (excluding -v)
#LDFLAGS += -Wl,--trace
# NOTE: -rdynamic is only for linking (not compilation), used to export symbols for stacktrace
LDFLAGS = $(LDDIR) -rdynamic
LINK = $(CC) $(LDFLAGS)
LINK_SHARED = $(CC) $(LDFLAGS) -shared

##############################################################################
# Compilation commands

# Compile C to object file while generating dependency
COMPILE = $(CC) $(CPPFLAGS) $(CFLAGS) -c
OUTPUT_OPTION ?= -o $@
%.o: %.c
	$(COMPILE) $< $(OUTPUT_OPTION)
%.opp: %.cpp
	$(COMPILE) $< $(OUTPUT_OPTION)

# Compile C to position independent object file while generating dependency
COMPILE_SHARED = $(CC) $(CPPFLAGS) $(CFLAGS_SHARED) -c
%.shared.o: %.c
	$(COMPILE_SHARED) $< $(OUTPUT_OPTION)
%.shared.opp: %.cpp
	$(COMPILE_SHARED) $< $(OUTPUT_OPTION)

##############################################################################
# Link and archive examples

# Link executable binary from objects
#%: %.o
#	$(LINK) $^ $(LDLIBS) $(OUTPUT_OPTION)

# Link shared library from objects
#%.so:
#	$(LINK_SHARED) $^ $(LDLIBS) $(OUTPUT_OPTION)

# Archive static library from objects (you can use $(LDDIR) $(LDLIBS) to pack static thrid-party libraries)
#libcommon.a: $(XXX_OBJECTS)
#	ar -rcs $@ $^

# Archive position independent static library from objects (you can use $(LDDIR) $(LDLIBS) to pack static thrid-party libraries)
#libcommon_shared.a: $(XXX_SHARED_OBJECTS)
#	ar -rcs $@ $^

##############################################################################
