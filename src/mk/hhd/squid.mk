# SQUID module

##############################################################################
# Preprocessing

# NOTE: src (i.e., REEF_DIRPATH) has been added into INCDIR in src/mk/reef.mk

##############################################################################
# Link

# SQUID module
SQUID_SRCFILES := $(wildcard $(REEF_DIRPATH)/hhd/squid/*.cpp)
SQUID_OBJS := $(SQUID_SRCFILES:.cpp=.opp)
SQUID_SHARED_OBJS := $(SQUID_SRCFILES:.cpp=.shared.opp)
DEPS += $(SQUID_SRCFILES:.cpp=.dpp)
CLEANS += $(SQUID_OBJS) $(SQUID_SHARED_OBJS)

# Update linked objects
LDOBJS += $(SQUID_OBJS)
