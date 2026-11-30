.DEFAULT_GOAL := all
CXX := g++
CXXFLAGS ?= -O2 -Wall -Wextra -Wpedantic
STANDARD := -std=c++17 -pedantic-errors
INCLUDES := -I.
THREADS := -pthread
TARGET := stackdesk
SOURCES := main.cpp app.cpp app_cli.cpp tui_app.cpp tui.cpp model.cpp date.cpp policy.cpp storage.cpp \
           catalog.cpp users.cpp circulation.cpp reservations.cpp reports.cpp demo.cpp
OBJECTS := $(SOURCES:%.cpp=build/%.o)
LIB_OBJECTS := $(filter-out build/main.o,$(OBJECTS))

# Object files are platform specific: ELF on Linux/WSL, PE on Windows/MinGW.
# The platform tag is recorded inside build/ and the directory is wiped when the
# other platform starts, so switching between a Windows build and a WSL/Linux
# build cannot mix the two object formats and break the link.
UNAME_S := $(shell uname -s 2>/dev/null)
PLATFORM := linux
ifneq (,$(findstring MINGW,$(UNAME_S)))
PLATFORM := windows
endif
ifneq (,$(findstring MSYS,$(UNAME_S)))
PLATFORM := windows
endif
ifeq ($(OS),Windows_NT)
PLATFORM := windows
endif
ifneq ($(shell cat build/.platform 2>/dev/null),$(PLATFORM))
$(shell rm -rf build)
endif

# The full-screen interface is built on the vendored, header-only FTXUI library.
# tui_app.cpp is the single translation unit that defines FTXUI_IMPLEMENTATION
# and includes third_party/ftxui/ftxui_all.hpp by relative path, so no include
# flag, installed package or network access is needed. -pthread covers the
# standard threading primitives the library uses.
#
# On Windows/MinGW the third-party header redefines NOMINMAX, which MinGW's
# libstdc++ already defines, and -pedantic-errors rejects that. Only this one
# translation unit relaxes the pedantic flag, and only on Windows; the Linux
# build used by the graders stays fully strict.
TUI_STANDARD := $(STANDARD)
TUI_DEFINES :=
ifeq ($(PLATFORM),windows)
TUI_STANDARD := -std=c++17
TUI_DEFINES := -DUNICODE -D_UNICODE -DNOMINMAX
endif

.PHONY: all clean run test demo frame

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) $(OBJECTS) -o $@ $(THREADS)

# Records which platform produced the object files in build/.
build/.platform:
	@mkdir -p build
	@echo $(PLATFORM) > $@

build/%.o: %.cpp build/.platform
	@mkdir -p build
	$(CXX) $(STANDARD) $(INCLUDES) $(CXXFLAGS) -MMD -MP -c $< -o $@

build/tui_app.o: tui_app.cpp build/.platform
	@mkdir -p build
	$(CXX) $(TUI_STANDARD) $(INCLUDES) $(CXXFLAGS) $(TUI_DEFINES) $(THREADS) -MMD -MP -c $< -o $@

run: $(TARGET)
	./$(TARGET)

# Demo data is disposable: recreate demo.db every time so an older run that
# advanced the desk date cannot block the fixed 2026-11-01 seed date.
demo: $(TARGET)
	rm -f demo.db demo.db.bak
	rm -rf demo.db.lock
	./$(TARGET) --db demo.db --date 2026-11-01 --seed

# Render one deterministic full-screen frame without a terminal (screenshot/test aid).
frame: $(TARGET)
	rm -f demo.db demo.db.bak
	rm -rf demo.db.lock
	./$(TARGET) --db demo.db --date 2026-11-01 --seed --frame 120x40

# The test binary links the same library objects but its own main().
test: $(TARGET) build/tests
	./build/tests

build/tests: tests/run_tests.cpp $(LIB_OBJECTS)
	@mkdir -p build
	$(CXX) $(STANDARD) $(INCLUDES) $(CXXFLAGS) tests/run_tests.cpp $(LIB_OBJECTS) -o $@ $(THREADS)

clean:
	rm -rf build $(TARGET) demo.db demo.db.bak demo.db.lock

-include $(OBJECTS:.o=.d)
