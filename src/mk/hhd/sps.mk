# SpS module

##############################################################################
# Preprocessing

# NOTE: src (i.e., REEF_DIRPATH) has been added into INCDIR in src/mk/reef.mk

##############################################################################
# Link

# SpS module
SPS_SRCFILES := $(wildcard $(REEF_DIRPATH)/hhd/sps/*.cpp)
SPS_OBJS := $(SPS_SRCFILES:.cpp=.opp)
SPS_SHARED_OBJS := $(SPS_SRCFILES:.cpp=.shared.opp)
DEPS += $(SPS_SRCFILES:.cpp=.dpp)
CLEANS += $(SPS_OBJS) $(SPS_SHARED_OBJS)

# Update linked objects
LDOBJS += $(SPS_OBJS)