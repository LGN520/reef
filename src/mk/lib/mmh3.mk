# MurmurHash3 module

##############################################################################
# Preprocessing

# NOTE: src (i.e., REEF_DIRPATH) has been added into INCDIR in src/mk/reef.mk

##############################################################################
# Link

# MurmurHash3 module
MMH3_SRCFILES := $(wildcard $(REEF_DIRPATH)/hash/mmh3/*.cpp)
MMH3_OBJS := $(MMH3_SRCFILES:.cpp=.opp)
MMH3_SHARED_OBJS := $(MMH3_SRCFILES:.cpp=.shared.opp)
DEPS += $(MMH3_SRCFILES:.cpp=.dpp)
CLEANS += $(MMH3_OBJS) $(MMH3_SHARED_OBJS)

# Update linked objects
LDOBJS += $(MMH3_OBJS)