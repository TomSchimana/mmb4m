# MMBasic for MacOS (MMB4M)
#
#   make                 build for Apple Silicon, the default
#   make ARCH=intel      build the x86_64 binary, from either kind of Mac
#   make clean           throw away the objects and the binary
#   make distclean       also throw away the SDL2 build
#
# The binary lands in bin/mmbasic. Everything in between lands in build/ and can
# be deleted at any time.
#
# Requirements: the Xcode Command Line Tools (xcode-select --install) and cmake
# (brew install cmake). SDL2 is downloaded and compiled in statically by this
# file, so the result is one executable that runs on a Mac with nothing else
# installed. That download is the only reason a build needs a network.

VERSION := $(shell cat VERSION 2>/dev/null || echo unknown)

# The port's version reaches the binary from this one file, so the banner,
# --version and MM.INFO$(VERSION) cannot drift from what is packaged and
# released. Version.h uses these when they are defined; without them a build
# would silently report MMB4L's version instead, which is what happened once.
V_PARTS := $(subst ., ,$(VERSION))
ifneq ($(words $(V_PARTS)),3)
    $(error VERSION reads '$(VERSION)', expected three parts like 0.1.0)
endif
VERSION_FLAGS := -DMMB4M_MAJOR=$(word 1,$(V_PARTS)) \
                 -DMMB4M_MINOR=$(word 2,$(V_PARTS)) \
                 -DMMB4M_MICRO=$(word 3,$(V_PARTS))

# Quiet by default. `make V=1` prints every command in full.
ifeq ($(V),1)
    Q :=
else
    Q := @
endif

# Apple Silicon by default; `make ARCH=intel` builds x86_64. docs/building.md says how.
ifeq ($(shell uname -s),Linux)
    ARCH ?= linux
else
    ARCH ?= silicon
endif

# A comment after a := assignment lands inside the value, trailing spaces and
# all, so the reasons go above the lines rather than beside them.
# Big Sur is the oldest macOS with Apple Silicon, and the oldest Apple's C++ library
# supports on Intel.
ifeq ($(ARCH),silicon)
    MACH := arm64
    MACOS_MIN := 11.0
else ifeq ($(ARCH),intel)
    MACH := x86_64
    MACOS_MIN := 11.0
else ifneq ($(ARCH),linux)
    $(error ARCH must be silicon or intel, not '$(ARCH)')
endif

BUILD := build/$(ARCH)
BIN   := bin/mmbasic

# --- SDL2 ---------------------------------------------------------------------
# Homebrew's "sdl2" formula is deliberately not used: it is sdl2-compat these
# days, the SDL2 API on top of SDL3, and it carries a higher minimum macOS
# version than we target.
SDL_VERSION := 2.32.10
SDL_DIR     := build/sdl2/$(ARCH)
SDL_PREFIX  := $(SDL_DIR)/install
SDL_CONFIG  := $(SDL_PREFIX)/bin/sdl2-config
SDL_URL     := https://github.com/libsdl-org/SDL/releases/download/release-$(SDL_VERSION)/SDL2-$(SDL_VERSION).tar.gz

ifeq ($(ARCH),linux)
    CC_C      := gcc -std=gnu11
    CC_CXX    := g++ -std=c++20
    # The interpreter's speed depends on where GCC happens to put its functions, by
    # up to 10 percent from one build to the next; aligned, it is steady.
    LTO       := -flto=auto -falign-functions=64
    PLATFORM  := -D_FILE_OFFSET_BITS=64 -D_REENTRANT
    SDL_FLAGS := $(shell sdl2-config --cflags)
    LIBS      := $(shell sdl2-config --libs) -lm
    SDL_DEP   :=
else
    CC_C      := clang
    CC_CXX    := clang++
    # As on Linux: without it one program took 6 percent more cycles on Apple Silicon
    # after a patch that does not touch what it runs, with the same instructions.
    LTO       := -flto -falign-functions=64
    PLATFORM  := -arch $(MACH) -mmacosx-version-min=$(MACOS_MIN)
    SDL_FLAGS := -I $(SDL_PREFIX)/include/SDL2 -I $(SDL_PREFIX)/include
    LIBS      := -L $(SDL_PREFIX)/lib $$($(SDL_CONFIG) --static-libs)
    SDL_DEP   := $(SDL_CONFIG)
endif

# --- What to compile ----------------------------------------------------------
# Upstream's build picks the "_linux" variant of every platform-split file on any
# non-Windows platform, macOS included, so the "_windows" ones are left out here
# or the link fails on duplicate symbols. The test-only files go with them.
C_SOURCES := $(shell find src -name '*.c' \
	! -path '*/gtest/*' ! -name '*stub*' ! -name 'keybuf_get_test.c' \
	! -name '*_windows.c' | sort)

# Since v0.8 there is C++ in the tree: toojpeg_streaming.cpp is compiled,
# toojpeg.cpp is the non-streaming variant upstream leaves out too. clang++
# compiles .c files as C++ despite the extension, with stricter rules of its own,
# so the two languages are compiled apart and joined at link time.
CPP_SOURCES := $(shell find src -name '*.cpp' ! -name 'toojpeg.cpp' | sort)

OBJECTS := $(C_SOURCES:%=$(BUILD)/%.o) $(CPP_SOURCES:%=$(BUILD)/%.o)
DEPS    := $(OBJECTS:.o=.d)

# Link-time optimisation lets the compiler inline across files, which the
# interpreter's small per-statement functions gain from: about 5 percent less
# time on scripts/bench.py's programs with GCC on Linux, about 6 with clang on a
# Mac. GCC wants =auto to use all cores for it; clang takes plain -flto.
#
# -DNDEBUG is what makes this a release build, as upstream's own Release
# configuration does: without it every assert() stays live and the interpreter
# logs at Info level, writing mmb4l.log into the working directory on every run.
COMMON_FLAGS := $(PLATFORM) -I src $(SDL_FLAGS) \
                -funsigned-char -O2 $(LTO) -DNDEBUG -MMD -MP $(VERSION_FLAGS)

# The compiler's warnings, as upstream's own build has them, but for the code of
# others: that is taken as it is.
WARNINGS := -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
            -Wno-unused-function
$(BUILD)/src/third_party/%.o: WARNINGS := -w

.PHONY: all clean distclean help
.DEFAULT_GOAL := all

all: $(BIN)

$(BIN): $(OBJECTS)
	@mkdir -p $(dir $@)
	@echo "  LINK   $@"
	$(Q)$(CC_CXX) -o $@ $(OBJECTS) $(PLATFORM) -O2 $(LTO) $(LIBS)
ifneq ($(ARCH),linux)
	@# Ad-hoc signature. Without one macOS refuses to run the file at all on
	@# Apple Silicon. It does not make the binary trusted, it makes it launchable.
	@codesign -s - --force $@
	@echo "built $@ for $(MACH), macOS $(MACOS_MIN) and later"
else
	@echo "built $@"
endif

$(BUILD)/%.c.o: %.c | $(SDL_DEP)
	@mkdir -p $(dir $@)
	@echo "  CC     $<"
	$(Q)$(CC_C) -c $< $(COMMON_FLAGS) $(WARNINGS) -o $@

$(BUILD)/%.cpp.o: %.cpp | $(SDL_DEP)
	@mkdir -p $(dir $@)
	@echo "  CXX    $<"
	$(Q)$(CC_CXX) -c $< $(COMMON_FLAGS) $(WARNINGS) -o $@

$(SDL_CONFIG):
	@echo "=== building SDL2 $(SDL_VERSION) statically for $(MACH) ==="
	@command -v cmake > /dev/null || \
	    { echo "cmake is missing. brew install cmake" >&2; exit 1; }
	@rm -rf $(SDL_DIR) && mkdir -p $(SDL_DIR)
	$(Q)curl -sSL $(SDL_URL) | tar xz -C $(SDL_DIR) --strip-components=1
	@mkdir -p $(SDL_DIR)/cmake-build
	$(Q)cd $(SDL_DIR)/cmake-build && cmake .. \
	    -DCMAKE_OSX_ARCHITECTURES=$(MACH) \
	    -DCMAKE_OSX_DEPLOYMENT_TARGET=$(MACOS_MIN) \
	    -DCMAKE_BUILD_TYPE=Release \
	    -DCMAKE_INSTALL_PREFIX=$(abspath $(SDL_PREFIX)) \
	    -DSDL_STATIC=ON -DSDL_SHARED=OFF -DSDL_TEST=OFF > /dev/null
	$(Q)cd $(SDL_DIR)/cmake-build && cmake --build . --config Release \
	    -j $(shell sysctl -n hw.ncpu) $(if $(Q),> /dev/null,)
	$(Q)cd $(SDL_DIR)/cmake-build && cmake --install . > /dev/null
	@echo "=== SDL2 ready ==="

clean:
	rm -rf build/silicon build/intel build/linux bin

distclean: clean
	rm -rf build

help:
	@echo "make                 build for Apple Silicon (the default)"
	@echo "make ARCH=intel      build the x86_64 binary"
	@echo "make clean           objects and binary"
	@echo ""
	@echo "add V=1 to any of them to see the commands in full"
	@echo "make distclean       also the SDL2 build"

-include $(DEPS)
