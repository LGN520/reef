##############################################################################
# Global variables

# NOTE: used by exp scripts to parse library path -> "JSON value: " MUST be the same as scripts/tools/parse_setting.py
LIBRARY_DIRPATH = $(shell python3 -m scripts.tools.parse_setting library_dirpath | tail -n 1 | sed -n 's/^JSON value: \(.*\)/\1/p')

##############################################################################
# Include other Makefiles

# Basic recipes
include src/mk/recipes.mk

# Reef module
include src/mk/reef.mk

# Other HHDs
include src/mk/hhd/cms.mk
include src/mk/hhd/heavykeeper.mk
include src/mk/hhd/qmax.mk
include src/mk/hhd/sps.mk
include src/mk/hhd/squid.mk

# Third-party libraries
include src/mk/lib/mmh3.mk
include src/mk/lib/boost.mk
include src/mk/lib/pcap.mk

##############################################################################
# Rules for executable files

global_preprocess: src/global_preprocess.opp $(LDOBJS)
	$(LINK) $^ $(LDLIBS) $(OUTPUT_OPTION)
DEPS += src/global_preprocess.d
CLEANS += src/global_preprocess.opp

global_test: src/global_test.opp $(LDOBJS)
	$(LINK) $^ $(LDLIBS) $(OUTPUT_OPTION)
DEPS += src/global_test.d
CLEANS += src/global_test.opp

recent_preprocess: src/recent_preprocess.opp $(LDOBJS)
	$(LINK) $^ $(LDLIBS) $(OUTPUT_OPTION)
DEPS += src/recent_preprocess.d
CLEANS += src/recent_preprocess.opp

recent_test: src/recent_test.opp $(LDOBJS)
	$(LINK) $^ $(LDLIBS) $(OUTPUT_OPTION)
DEPS += src/recent_test.d
CLEANS += src/recent_test.opp

perf_test: src/perf_test.opp $(LDOBJS)
	$(LINK) $^ $(LDLIBS) $(OUTPUT_OPTION)
DEPS += src/perf_test.d
CLEANS += src/perf_test.opp

dynamic_recent_test: src/dynamic_recent_test.opp $(LDOBJS)
	$(LINK) $^ $(LDLIBS) $(OUTPUT_OPTION)
DEPS += src/dynamic_recent_test.d
CLEANS += src/dynamic_recent_test.opp

dynamic_perf_test: src/dynamic_perf_test.opp $(LDOBJS)
	$(LINK) $^ $(LDLIBS) $(OUTPUT_OPTION)
DEPS += src/dynamic_perf_test.d
CLEANS += src/dynamic_perf_test.opp

trace_analysis: src/trace_analysis.opp $(LDOBJS)
	$(LINK) $^ $(LDLIBS) $(OUTPUT_OPTION)
DEPS += src/trace_analysis.d
CLEANS += src/trace_analysis.opp

##############################################################################
# Make command goals

# Target executable files
TARGETS := global_preprocess global_test recent_preprocess recent_test perf_test dynamic_recent_test dynamic_perf_test trace_analysis
all: $(TARGETS)

# Clean
clean:
	rm -rf $(CLEANS) $(DEPS) $(TARGETS)

# Default command goal
.DEFAULT_GOAL := all

# NOTE: .PHONY indicates that the entry points are not files
.PHONY: all clean

# Include dependencies if not `make clean`
# NOTE: $(MAKECMDGOALS) indicates the given command goal (e.g., all and clean)
ifneq ($(MAKECMDGOALS), clean)
-include $(DEPS)
endif
