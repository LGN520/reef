# CMS module

##############################################################################
# Preprocessing

# NOTE: src (i.e., REEF_DIRPATH) has been added into INCDIR in src/mk/reef.mk

##############################################################################
# Link

# CMS module
CMS_SRCFILES := $(wildcard $(REEF_DIRPATH)/hhd/cms/*.cpp)
CMS_OBJS := $(CMS_SRCFILES:.cpp=.opp)
CMS_SHARED_OBJS := $(CMS_SRCFILES:.cpp=.shared.opp)
DEPS += $(CMS_SRCFILES:.cpp=.dpp)
CLEANS += $(CMS_OBJS) $(CMS_SHARED_OBJS)

# Update linked objects
LDOBJS += $(CMS_OBJS)