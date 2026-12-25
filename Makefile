CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra
OPTFLAGS ?= -O2
DEBUGFLAGS ?= -g -O0 -fsanitize=address,undefined
TESTFLAGS ?= -g -O1 -fsanitize=address,undefined

CONSOLE_DIR ?= $(if $(wildcard external/console/advancedConsole.h),external/console,../console)
IMGCAT_DIR ?= $(if $(wildcard external/imgcat/colorMap.h),external/imgcat,../imgcat)
BUILD_DIR ?= build
TARGET ?= consolecity
TEST_MAPPING ?= 0

LDFLAGS ?= -lncursesw -lpthread

CORE_SRCS := \
	src/platform/graphics_backend.cpp \
	src/math/geometry.cpp \
	src/render/camera.cpp \
	src/render/target.cpp \
	src/render/sprite.cpp \
	src/sim/sim_clock.cpp \
	src/sim/economy.cpp \
	src/sim/simulation.cpp \
	src/sim/zone_growth.cpp \
	src/world/entities.cpp \
	src/world/game.cpp \
	src/world/zoning.cpp \
	src/world/save_load.cpp \
	src/ui/ui_state.cpp \
	src/ui/display.cpp

APP_SRCS := $(CORE_SRCS) src/main.cpp
EXT_SRCS := $(CONSOLE_DIR)/advancedConsole.cpp $(CONSOLE_DIR)/console.linux.cpp
TEST_SRCS := $(CORE_SRCS) tests/unit_tests.cpp

COMMON_INCLUDES := -Isrc -isystem $(CONSOLE_DIR) -isystem $(IMGCAT_DIR) -isystem $(IMGCAT_DIR)/third_party
TEST_INCLUDES := -Isrc -Itests/mocks -DCONSOLECITY_HEADLESS_TEST

EXTRA_DEFS :=
ifeq ($(TEST_MAPPING),1)
EXTRA_DEFS += -DTEST_MAPPING
endif

APP_OBJS := $(patsubst %.cpp,$(BUILD_DIR)/release/%.o,$(APP_SRCS))
EXT_OBJS := $(BUILD_DIR)/release/ext/advancedConsole.o $(BUILD_DIR)/release/ext/console.linux.o

.PHONY: all debug palette test clean help check-deps

all: check-deps $(TARGET)

check-deps:
	@test -f "$(CONSOLE_DIR)/advancedConsole.h" || (echo "Error: missing $(CONSOLE_DIR)/advancedConsole.h (run 'git submodule update --init' or set CONSOLE_DIR=...)" >&2; exit 1)
	@test -f "$(IMGCAT_DIR)/stb_image.h" -o -f "$(IMGCAT_DIR)/third_party/stb_image.h" || (echo "Error: missing stb_image.h under $(IMGCAT_DIR) (run 'git submodule update --init' or set IMGCAT_DIR=...)" >&2; exit 1)

$(BUILD_DIR)/release/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(OPTFLAGS) $(EXTRA_DEFS) $(COMMON_INCLUDES) -c $< -o $@

$(BUILD_DIR)/release/ext/advancedConsole.o: $(CONSOLE_DIR)/advancedConsole.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(OPTFLAGS) -w -I$(CONSOLE_DIR) -c $< -o $@

$(BUILD_DIR)/release/ext/console.linux.o: $(CONSOLE_DIR)/console.linux.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(OPTFLAGS) -w -I$(CONSOLE_DIR) -c $< -o $@

$(TARGET): $(APP_OBJS) $(EXT_OBJS)
	$(CXX) $(CXXFLAGS) $(OPTFLAGS) $^ -o $@ $(LDFLAGS)

debug: check-deps
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(DEBUGFLAGS) $(EXTRA_DEFS) $(COMMON_INCLUDES) $(APP_SRCS) $(EXT_SRCS) -o $(TARGET)_debug $(LDFLAGS)

palette: check-deps
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(OPTFLAGS) -DTEST_MAPPING $(COMMON_INCLUDES) $(APP_SRCS) $(EXT_SRCS) -o $(TARGET)_palette $(LDFLAGS)

test:
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(TESTFLAGS) $(TEST_INCLUDES) $(TEST_SRCS) -o $(BUILD_DIR)/unit_tests
	./$(BUILD_DIR)/unit_tests

clean:
	rm -rf $(BUILD_DIR) $(TARGET) $(TARGET)_debug $(TARGET)_palette

help:
	@echo "ConsoleCity (TTY CITY) build targets:"
	@echo "  make [all]           Build $(TARGET) (uses external/ submodules by default, or CONSOLE_DIR/IMGCAT_DIR)"
	@echo "  make debug           Build $(TARGET)_debug with ASan/UBSan and debug symbols"
	@echo "  make palette         Build $(TARGET)_palette with -DTEST_MAPPING (palette.csv)"
	@echo "  make test            Build and run headless unit tests (no external deps required)"
	@echo "  make clean           Remove build artifacts"
