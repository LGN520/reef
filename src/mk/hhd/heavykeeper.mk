# HeavyKeeper module

##############################################################################
# Preprocessing

# NOTE: src (i.e., REEF_DIRPATH) has been added into INCDIR in src/mk/reef.mk

##############################################################################
# Link

# HeavyKeeper module
HEAVYKEEPER_SRCFILES := $(wildcard $(REEF_DIRPATH)/hhd/heavykeeper/*.cpp)
HEAVYKEEPER_OBJS := $(HEAVYKEEPER_SRCFILES:.cpp=.opp)
HEAVYKEEPER_SHARED_OBJS := $(HEAVYKEEPER_SRCFILES:.cpp=.shared.opp)
DEPS += $(HEAVYKEEPER_SRCFILES:.cpp=.dpp)
CLEANS += $(HEAVYKEEPER_OBJS) $(HEAVYKEEPER_SHARED_OBJS)

# Update linked objects
LDOBJS += $(HEAVYKEEPER_OBJS)