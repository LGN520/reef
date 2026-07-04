# Reef module

##############################################################################
# Preprocessing

REEF_DIRPATH := src
REEF_INCDIR = -I$(REEF_DIRPATH)
INCDIR += $(REEF_INCDIR)

##############################################################################
# Link

# Global module
GLOBAL_SRCFILES := $(wildcard $(REEF_DIRPATH)/global/*.cpp)
GLOBAL_OBJS := $(GLOBAL_SRCFILES:.cpp=.opp)
GLOBAL_SHARED_OBJS := $(GLOBAL_SRCFILES:.cpp=.shared.opp)
DEPS += $(GLOBAL_SRCFILES:.cpp=.dpp)
CLEANS += $(GLOBAL_OBJS) $(GLOBAL_SHARED_OBJS)

# Hash module
HASH_SRCFILES := $(wildcard $(REEF_DIRPATH)/hash/*.cpp)
HASH_OBJS := $(HASH_SRCFILES:.cpp=.opp)
HASH_SHARED_OBJS := $(HASH_SRCFILES:.cpp=.shared.opp)
DEPS += $(HASH_SRCFILES:.cpp=.dpp)
CLEANS += $(HASH_OBJS) $(HASH_SHARED_OBJS)

# Heavy hitter detection (HHD) module
HHD_SRCFILES := $(wildcard $(REEF_DIRPATH)/hhd/*.cpp) $(wildcard $(REEF_DIRPATH)/hhd/reef/*.cpp)
HHD_OBJS := $(HHD_SRCFILES:.cpp=.opp)
HHD_SHARED_OBJS := $(HHD_SRCFILES:.cpp=.shared.opp)
DEPS += $(HHD_SRCFILES:.cpp=.dpp)
CLEANS += $(HHD_OBJS) $(HHD_SHARED_OBJS)

# Item module
ITEM_SRCFILES := $(wildcard $(REEF_DIRPATH)/item/*.cpp)
ITEM_OBJS := $(ITEM_SRCFILES:.cpp=.opp)
ITEM_SHARED_OBJS := $(ITEM_SRCFILES:.cpp=.shared.opp)
DEPS += $(ITEM_SRCFILES:.cpp=.dpp)
CLEANS += $(ITEM_OBJS) $(ITEM_SHARED_OBJS)

# Key module
KEY_SRCFILES := $(wildcard $(REEF_DIRPATH)/key/*.cpp)
KEY_OBJS := $(KEY_SRCFILES:.cpp=.opp)
KEY_SHARED_OBJS := $(KEY_SRCFILES:.cpp=.shared.opp)
DEPS += $(KEY_SRCFILES:.cpp=.dpp)
CLEANS += $(KEY_OBJS) $(KEY_SHARED_OBJS)

# Trace analyzer module
TRACE_ANALYZER_SRCFILES := $(wildcard $(REEF_DIRPATH)/trace_analyzer/*.cpp)
TRACE_ANALYZER_OBJS := $(TRACE_ANALYZER_SRCFILES:.cpp=.opp)
TRACE_ANALYZER_SHARED_OBJS := $(TRACE_ANALYZER_SRCFILES:.cpp=.shared.opp)
DEPS += $(TRACE_ANALYZER_SRCFILES:.cpp=.dpp)
CLEANS += $(TRACE_ANALYZER_OBJS) $(TRACE_ANALYZER_SHARED_OBJS)

# Trace loader module
TRACE_LOADER_SRCFILES := $(wildcard $(REEF_DIRPATH)/trace_loader/*.cpp)
TRACE_LOADER_OBJS := $(TRACE_LOADER_SRCFILES:.cpp=.opp)
TRACE_LOADER_SHARED_OBJS := $(TRACE_LOADER_SRCFILES:.cpp=.shared.opp)
DEPS += $(TRACE_LOADER_SRCFILES:.cpp=.dpp)
CLEANS += $(TRACE_LOADER_OBJS) $(TRACE_LOADER_SHARED_OBJS)

# Utils module
UTILS_SRCFILES := $(wildcard $(REEF_DIRPATH)/utils/*.cpp)
UTILS_OBJS := $(UTILS_SRCFILES:.cpp=.opp)
UTILS_SHARED_OBJS := $(UTILS_SRCFILES:.cpp=.shared.opp)
DEPS += $(UTILS_SRCFILES:.cpp=.dpp)
CLEANS += $(UTILS_OBJS) $(UTILS_SHARED_OBJS)

# Update linked objects
LDOBJS += $(GLOBAL_OBJS) $(HASH_OBJS) $(HHD_OBJS) $(ITEM_OBJS) $(KEY_OBJS) $(TRACE_ANALYZER_OBJS) $(TRACE_LOADER_OBJS) $(UTILS_OBJS)
