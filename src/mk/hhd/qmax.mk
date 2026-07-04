# q-MAX module

##############################################################################
# Preprocessing

# NOTE: src (i.e., REEF_DIRPATH) has been added into INCDIR in src/mk/reef.mk

##############################################################################
# Link

# q-MAX module
QMAX_SRCFILES := $(wildcard $(REEF_DIRPATH)/hhd/qmax/*.cpp)
QMAX_OBJS := $(QMAX_SRCFILES:.cpp=.opp)
QMAX_SHARED_OBJS := $(QMAX_SRCFILES:.cpp=.shared.opp)
DEPS += $(QMAX_SRCFILES:.cpp=.dpp)
CLEANS += $(QMAX_OBJS) $(QMAX_SHARED_OBJS)

# Update linked objects
LDOBJS += $(QMAX_OBJS)