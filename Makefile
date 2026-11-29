.DEFAULT_GOAL := all
CXX := g++
CXXFLAGS ?= -O2 -Wall -Wextra -Wpedantic
STANDARD := -std=c++17 -pedantic-errors
INCLUDES := -I.
TARGET := stackdesk
SOURCES := main.cpp app.cpp tui.cpp model.cpp date.cpp policy.cpp storage.cpp \
           catalog.cpp users.cpp circulation.cpp reservations.cpp reports.cpp
OBJECTS := $(SOURCES:%.cpp=build/%.o)
LIB_OBJECTS := $(filter-out build/main.o,$(OBJECTS))

.PHONY: all clean run test demo

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) $(OBJECTS) -o $@

build/%.o: %.cpp
	@mkdir -p build
	$(CXX) $(STANDARD) $(INCLUDES) $(CXXFLAGS) -MMD -MP -c $< -o $@

run: $(TARGET)
	./$(TARGET)

demo: $(TARGET)
	./$(TARGET) --db demo.db --date 2026-11-01 --seed

# The test binary links the same library objects but its own main().
test: $(TARGET) build/tests
	./build/tests

build/tests: tests/run_tests.cpp $(LIB_OBJECTS)
	@mkdir -p build
	$(CXX) $(STANDARD) $(INCLUDES) $(CXXFLAGS) tests/run_tests.cpp $(LIB_OBJECTS) -o $@

clean:
	rm -rf build $(TARGET) demo.db demo.db.bak

-include $(OBJECTS:.o=.d)
