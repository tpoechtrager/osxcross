# Builds the unit and driver tests of the wrapper.
#
#   make              builds obj/unit-tests and the wrapper binaries
#   make check        builds and runs everything
#   make clean
#
#   CXX=...           the C++ compiler (default: clang++, as for the
#                     wrapper itself, see tools/tools.sh; g++ without it)
#   SANITIZE=...      sanitizers (default: address,undefined; none on OpenBSD)
#   OPTIMIZE=...      the -O level (default: 1)
#   COVERAGE=1        build with Clang's source-based coverage (see
#                     README.md, "Coverage"); needs a Clang as CXX
#   V=1               print the whole commands instead of "CXX <file>"
#   PYTHON=...        the Python 3 that writes the test data (default:
#                     python3)
#   DATA=...          where the test data goes (default: obj/data)
#
# Everything is built into obj/ (not into ../src/obj). The wrapper sources
# are compiled here with a fixed configuration, so that the tests do not
# depend on how the wrapper was installed.

HERE := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
SRC := $(abspath $(HERE)../src)
OBJ := $(HERE)obj
DATA ?= $(OBJ)/data
HOST_OS := $(shell uname -s)

# GNU make predefines CXX as g++, so ?= would never assign.
ifeq ($(origin CXX),default)
CXX := $(shell command -v clang++ 2>/dev/null || echo g++)
endif
ifeq ($(HOST_OS),OpenBSD)
SANITIZE ?=
else
SANITIZE ?= address,undefined
endif
OPTIMIZE ?= 1
PYTHON ?= python3
COVERAGE ?=

# A short line per step, or with V=1 the whole command.
Q = $(if $(filter 1,$(V)),,@)
show = $(if $(filter 1,$(V)),,@echo "  $(1)")

# The version string of the wrapper in the tests.
TEST_VERSION = test

COMMON_FLAGS = -g -O$(OPTIMIZE) -Wall -Wextra -MMD -MP
ifneq ($(strip $(SANITIZE)),)
COMMON_FLAGS += -fsanitize=$(SANITIZE) -fno-omit-frame-pointer
endif

ifneq ($(strip $(COVERAGE)),)
COMMON_FLAGS += -fprofile-instr-generate -fcoverage-mapping
# execvp() and raise() end a process without writing its coverage data, see
# coverage-exec.cpp.
COVERAGE_OBJ = $(OBJ)/coverage-exec.o
COVERAGE_LINK = -Wl,--wrap=execvp -Wl,--wrap=raise $(COVERAGE_OBJ)
endif

# The wrapper is built with -std=c++0x, as by ../src/Makefile.
WRAPPER_FLAGS = -std=c++0x -Wno-missing-field-initializers -I$(SRC)
ifneq ($(HOST_OS),Darwin)
WRAPPER_FLAGS += -isystem $(SRC)/quirks/include
endif
ifeq ($(HOST_OS),FreeBSD)
WRAPPER_LIBS = -lutil
else ifeq ($(HOST_OS),Linux)
WRAPPER_LIBS = -lrt
endif

# $(call defines,<variant>): the configuration of the wrapper of a variant
# (see WRAPPERS below).
defines = \
  -DOSXCROSS_VERSION='"$(TEST_VERSION)"' \
  -DOSXCROSS_BUILD_FLAVOR='"$(FLAVOR_$(1))"' \
  -DOSXCROSS_TARGET='"$(TARGET_$(1))"' \
  -DOSXCROSS_DEFAULT_DEPLOYMENT_TARGET='"$(DT_$(1))"' \
  -DOSXCROSS_LINKER_VERSION='"$(LINKER_$(1))"' \
  -DOSXCROSS_LIBLTO_PATH='""' \
  -DOSXCROSS_BUILD_DIR='"/nonexistent"' \
  -DOSXCROSS_SUPPORTED_ARCHS='"$(ARCHS_$(1))"' \
  -DOSXCROSS_GCC_TARGET_ARCHS='"$(GCC_ARCHS_$(1))"'

# Sources of the wrapper that the test program links (everything except
# main.cpp, driver/commandopts.cpp and the programs).
LIB_SRCS = \
  tools/tools.cpp \
  tools/json.cpp \
  tools/plist.cpp \
  tools/process.cpp \
  tools/response-file.cpp \
  tools/build-config.cpp \
  tools/toolchain.cpp \
  tools/sdk.cpp \
  driver/target/target.cpp \
  driver/target/target-compiler.cpp \
  driver/target/target-clang.cpp \
  driver/target/target-gcc.cpp \
  driver/target/target-archs.cpp \
  driver/target/target-sdk.cpp \
  driver/target/target-cxx-stdlib.cpp \
  driver/target/target-macports.cpp \
  driver/target/target-legacy.cpp \
  driver/tool-name.cpp \
  programs/argument-parser.cpp

# All sources of the wrapper (see ../src/Makefile).
WRAPPER_SRCS = \
  main.cpp \
  driver/commandopts.cpp \
  driver/upstream-commandopts/options.cpp \
  $(LIB_SRCS) \
  programs/programs.cpp \
  programs/osxcross/osxcross-version.cpp \
  programs/osxcross/osxcross-env.cpp \
  programs/osxcross/osxcross-conf.cpp \
  programs/host/osxcross-man.cpp \
  programs/host/pkg-config.cpp \
  programs/macos/sw_vers.cpp \
  programs/xcode/xcrun.cpp \
  programs/xcode/xcodebuild.cpp \
  programs/xcode/sdk-option.cpp \
  programs/llvm/lipo.cpp \
  programs/llvm/ld.cpp \
  programs/llvm/as.cpp

# The framework and the tests, in tests/ and up to two levels below it.
TEST_SRCS := $(filter-out %/coverage-exec.cpp, \
               $(wildcard $(HERE)framework/*.cpp $(HERE)tests/*.cpp \
                          $(HERE)tests/*/*.cpp $(HERE)tests/*/*/*.cpp))

# The wrapper binaries of the driver tests. The values are those that
# build.sh sets for the SDK of the variant (the SDK_VERSION case of
# build.sh, STABLE_LINKER_VERSION and LATEST_LINKER_VERSION, and build_gcc.sh
# for the GCC architectures: the GCC with arm64 support, as built by
# build_gcc_with_arm64_support.sh):
#
# The name of a variant is the build flavor and the SDK of the installation
# (harness::Installation in framework/harness.h):
#
#   *-sdk27.3:       as build.sh sets them for SDK 27.3. The llvm flavor
#                    has no x86_64h (ld64.lld cannot link it) and no linker
#                    version.
#   stable-sdk10.13: as build.sh sets them for SDK 10.13 with the stable
#                    flavor (i386, x86_64h, default deployment target 10.6).
#   stable-sdk14.5:  as build.sh sets them for SDK 14.5 with the stable
#                    flavor (arm64 and default deployment target 10.13,
#                    below the 11.0 that arm64 needs), with a GCC built
#                    without arm64, as ./build_gcc.sh does with a GCC that
#                    cannot target it.
WRAPPERS = llvm-sdk27.3 stable-sdk27.3 latest-sdk27.3 stable-sdk10.13 \
           stable-sdk14.5
FLAVOR_llvm-sdk27.3 = llvm
FLAVOR_stable-sdk27.3 = stable
FLAVOR_stable-sdk10.13 = stable
FLAVOR_stable-sdk14.5 = stable
FLAVOR_latest-sdk27.3 = latest
SDK_llvm-sdk27.3 = 27.3
SDK_stable-sdk27.3 = 27.3
SDK_stable-sdk10.13 = 10.13
SDK_stable-sdk14.5 = 14.5
SDK_latest-sdk27.3 = 27.3
TARGET_llvm-sdk27.3 = darwin27.3
TARGET_stable-sdk27.3 = darwin27.3
TARGET_stable-sdk10.13 = darwin17
TARGET_stable-sdk14.5 = darwin23.5
TARGET_latest-sdk27.3 = darwin27.3
ARCHS_llvm-sdk27.3 = arm64 arm64e x86_64
ARCHS_stable-sdk27.3 = arm64 arm64e x86_64 x86_64h
ARCHS_stable-sdk10.13 = i386 x86_64 x86_64h
ARCHS_stable-sdk14.5 = arm64 arm64e x86_64 x86_64h
ARCHS_latest-sdk27.3 = arm64 arm64e x86_64 x86_64h
GCC_ARCHS_llvm-sdk27.3 = aarch64 x86_64
GCC_ARCHS_stable-sdk27.3 = aarch64 x86_64
GCC_ARCHS_stable-sdk10.13 = x86_64 i386
GCC_ARCHS_stable-sdk14.5 = x86_64
GCC_ARCHS_latest-sdk27.3 = aarch64 x86_64
DT_llvm-sdk27.3 = 12.0
DT_stable-sdk27.3 = 12.0
DT_stable-sdk10.13 = 10.6
DT_stable-sdk14.5 = 10.13
DT_latest-sdk27.3 = 12.0
LINKER_llvm-sdk27.3 =
LINKER_stable-sdk27.3 = 711
LINKER_stable-sdk10.13 = 711
LINKER_stable-sdk14.5 = 711
LINKER_latest-sdk27.3 = 957.1

WRAPPER_BINS = $(addprefix $(OBJ)/wrapper-,$(WRAPPERS))
TEST_BIN = $(OBJ)/unit-tests
TEST_OBJS = $(patsubst $(HERE)%.cpp,$(OBJ)/test/%.o,$(TEST_SRCS)) \
            $(OBJ)/test/variants.o \
            $(addprefix $(OBJ)/lib/,$(LIB_SRCS:.cpp=.o))

.PHONY: all check clean FORCE print-variants
all: $(TEST_BIN) $(WRAPPER_BINS) $(DATA)/.generated

# The names of the wrapper variants, for run.sh.
print-variants:
	@echo $(WRAPPERS)

# The table of the variants for the driver tests (framework/variants.h), in
# the order of harness::Flavor.
$(OBJ)/variants.cpp: $(HERE)Makefile
	@mkdir -p $(@D)
	@{ echo '// Generated by the Makefile.'; \
	   echo '#include "framework/variants.h"'; \
	   echo 'namespace harness {'; \
	   echo 'const VariantInfo Variants[] = {'; \
	   $(foreach w,$(WRAPPERS), \
	     echo '  {"$(w)", "$(FLAVOR_$(w))", "$(SDK_$(w))", "$(TARGET_$(w))",'; \
	     echo '   "$(ARCHS_$(w))", "$(GCC_ARCHS_$(w))", "$(DT_$(w))"},';) \
	   echo '};'; \
	   echo 'const size_t VariantCount = sizeof(Variants) / sizeof(Variants[0]);'; \
	   echo '} // namespace harness'; } > $@

# The test data is written by a script and its modules. It is written again
# if one of them changes, and it is not part of the repository.
$(DATA)/.generated: $(HERE)scripts/gen-fixtures.py \
                    $(wildcard $(HERE)scripts/fixtures/*.py) $(OBJ)/.config
	$(call show,GEN test fixtures in $(DATA))
	$(Q)$(PYTHON) -I $< --out $(DATA) >/dev/null || { echo "make: cannot run $(PYTHON) (3.4 or later) for the test data" >&2; exit 1; }
	@touch $@

# Objects are rebuilt if the compiler or its flags change.
CONFIG = $(CXX)|$(SANITIZE)|$(OPTIMIZE)|$(TEST_VERSION)|$(DATA)|\
         $(foreach w,$(WRAPPERS),$(call defines,$(w)))|\
         $(COVERAGE)|$(PYTHON)
# The text goes through the environment, so that the quotes in the defines of
# the wrapper do not matter.
$(OBJ)/.config: export UT_CONFIG = $(CONFIG)
$(OBJ)/.config: FORCE
	@mkdir -p $(OBJ)
	@printf '%s\n' "$$UT_CONFIG" | cmp -s - $@ || \
	  printf '%s\n' "$$UT_CONFIG" > $@

# The flags of the objects. A recipe is one line, so that V=1 prints each
# command as one line.
LIB_FLAGS = $(COMMON_FLAGS) $(WRAPPER_FLAGS) $(call defines,stable-sdk27.3) \
            $(RECOVER)
TEST_FLAGS = $(COMMON_FLAGS) -std=c++11 -I$(HERE) -I$(SRC) \
             $(call defines,stable-sdk27.3) \
             -DUT_SOURCE_DIR='"$(patsubst %/,%,$(HERE))"' \
             -DUT_DATA_DIR='"$(DATA)"' $(RECOVER)

# The test program links the sources of the wrapper, built for the stable
# flavor.
$(OBJ)/lib/%.o: $(SRC)/%.cpp $(OBJ)/.config
	@mkdir -p $(@D)
	$(call show,CXX $(notdir $<))
	$(Q)$(CXX) $(LIB_FLAGS) -c -o $@ $<

$(OBJ)/test/variants.o: $(OBJ)/variants.cpp $(OBJ)/.config
	@mkdir -p $(@D)
	$(call show,CXX $(notdir $<))
	$(Q)$(CXX) $(COMMON_FLAGS) -std=c++11 -I$(HERE) -c -o $@ $<

$(OBJ)/test/%.o: $(HERE)%.cpp $(OBJ)/.config
	@mkdir -p $(@D)
	$(call show,CXX $(notdir $<))
	$(Q)$(CXX) $(TEST_FLAGS) -c -o $@ $<

# The test program stops at the first report of a sanitizer, so that a test
# cannot go on after undefined behavior. The wrapper binaries recover, and
# their report on standard error is what the driver tests read to fail with
# the message of the sanitizer (see checkSanitizers() in framework/
# harness.cpp). The variable is set for the prerequisites of the test program,
# which are the objects of the tests and of the wrapper libraries it links.
ifneq ($(strip $(SANITIZE)),)
$(TEST_BIN): RECOVER = -fno-sanitize-recover=all
endif

ifneq ($(strip $(COVERAGE)),)
$(COVERAGE_OBJ): $(HERE)framework/coverage-exec.cpp $(OBJ)/.config
	@mkdir -p $(@D)
	$(call show,CXX $(notdir $<))
	$(Q)$(CXX) $(COMMON_FLAGS) -std=c++11 -c -o $@ $<
endif

$(TEST_BIN): $(TEST_OBJS) $(COVERAGE_OBJ)
	$(call show,LD  $(notdir $@))
	$(Q)$(CXX) $(COMMON_FLAGS) -o $@ $(TEST_OBJS) $(COVERAGE_LINK) $(WRAPPER_LIBS)

# One wrapper binary per variant, with its own objects.
define wrapper_rules
WRAPPER_OBJS_$(1) = $$(addprefix $$(OBJ)/w-$(1)/,$$(WRAPPER_SRCS:.cpp=.o))

$$(OBJ)/w-$(1)/%.o: $$(SRC)/%.cpp $$(OBJ)/.config
	@mkdir -p $$(@D)
	$$(call show,CXX [$(1)] $$(notdir $$<))
	$$(Q)$$(CXX) $$(COMMON_FLAGS) $$(WRAPPER_FLAGS) $$(call defines,$(1)) -c -o $$@ $$<

$$(OBJ)/wrapper-$(1): $$(WRAPPER_OBJS_$(1)) $$(COVERAGE_OBJ)
	$$(call show,LD  $$(notdir $$@))
	$$(Q)$$(CXX) $$(COMMON_FLAGS) -o $$@ $$(WRAPPER_OBJS_$(1)) $$(COVERAGE_LINK) $$(WRAPPER_LIBS)
endef
$(foreach w,$(WRAPPERS),$(eval $(call wrapper_rules,$(w))))

check: all
	$(TEST_BIN)

clean:
	rm -rf $(OBJ)

# The dependency files that the compiler wrote for the objects of this
# Makefile.
DEPS = $(TEST_OBJS:.o=.d) $(COVERAGE_OBJ:.o=.d) \
       $(foreach w,$(WRAPPERS),$(addprefix $(OBJ)/w-$(w)/,$(WRAPPER_SRCS:.cpp=.d)))
-include $(DEPS)
