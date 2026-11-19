CXX ?= c++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS += -Iinclude

sources := $(wildcard src/*.cpp)
objects := $(patsubst src/%.cpp,build/%.o,$(sources))

.PHONY: all test clean
all: build/bminor

build/bminor: $(objects)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

build/%.o: src/%.cpp
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

test: build/bminor
	python3 -m unittest discover -s tests -v

clean:
	rm -rf build

-include $(objects:.o=.d)
