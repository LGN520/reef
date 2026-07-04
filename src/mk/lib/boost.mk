# boost module

##############################################################################
# Preprocessing

BOOST_DIRPATH := $(LIBRARY_DIRPATH)/boost-1.81.0
BOOST_INCDIR := -I$(BOOST_DIRPATH)/install/include
INCDIR += $(BOOST_INCDIR)

##############################################################################
# Link

BOOST_LDDIR := -L$(BOOST_DIRPATH)/install/lib
LDDIR += $(BOOST_LDDIR)

# Boost libs from $(BOOST_DIRPATH)/install/lib
#BOOST_LDLIBS := -l:libboost_program_options.a -l:libboost_json.a -l:libboost_system.a -l:libboost_filesystem.a -l:libboost_stacktrace_backtrace.a -l:libboost_thread.a
BOOST_LDLIBS := -l:libboost_program_options.so -l:libboost_json.so -l:libboost_system.so -l:libboost_filesystem.so -l:libboost_stacktrace_backtrace.so -l:libboost_thread.so
# Third-party libs from /usr/lib/gcc/x86_64-linux-gnu/9/ and /usr/lib/x86_64-linux-gnu/
BOOST_LDLIBS += -lbacktrace -ldl
LDLIBS += $(BOOST_LDLIBS)
