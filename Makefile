CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra
OPTFLAGS ?= -O2
DEBUGFLAGS ?= -g -O0 -fsanitize=address,undefined
TESTFLAGS ?= -g -O1 -fsanitize=address,undefined

CONSOLE_DIR ?= ../console
IMGCAT_DIR ?= ../imgcat
BUILD_DIR ?= build
TARGET ?= consolecity
TEST_MAPPING ?= 0

LDFLAGS ?= -lncursesw -lpthread

CORE_SRCS := \
	src/platform/graphics_backend.cpp \
	src/math/geometry.cpp \
	src/render/target.cpp \
	src/render/sprite.cpp \
	src/world/entities.cpp \
	src/world/game.cpp \
	src/ui/display.cpp

APP_SRCS := $(CORE_SRCS) src/main.cpp
EXT_SRCS := $(CONSOLE_DIR)/advancedConsole.cpp $(CONSOLE_DIR)/console.linux.cpp
TEST_SRCS := $(CORE_SRCS) tests/unit_tests.cpp

COMMON_INCLUDES := -Isrc -isystem $(CONSOLE_DIR) -isystem $(IMGCAT_DIR)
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
	@test -f "$(CONSOLE_DIR)/advancedConsole.h" || (echo "Error: missing $(CONSOLE_DIR)/advancedConsole.h (set CONSOLE_DIR=...)" >&2; exit 1)
	@test -f "$(IMGCAT_DIR)/stb_image.h" || (echo "Error: missing $(IMGCAT_DIR)/stb_image.h (set IMGCAT_DIR=...)" >&2; exit 1)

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
	@echo "  make [all]           Build $(TARGET) (override CONSOLE_DIR/IMGCAT_DIR/TEST_MAPPING=1)"
	@echo "  make debug           Build $(TARGET)_debug with ASan/UBSan and debug symbols"
	@echo "  make palette         Build $(TARGET)_palette with -DTEST_MAPPING (palette.csv)"
	@echo "  make test            Build and run headless unit tests (no external deps required)"
	@echo "  make clean           Remove build artifacts"
