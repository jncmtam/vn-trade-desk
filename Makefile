CXX      ?= c++
CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS += -Iinclude
LDLIBS   += -lcurl

LIB_SRC := $(filter-out src/main.cpp,$(wildcard src/*.cpp))
LIB_OBJ := $(LIB_SRC:src/%.cpp=build/%.o)

all: build/vtd build/vtd_tests

build/%.o: src/%.cpp $(wildcard include/vtd/*.hpp) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

build/vtd: build/main.o $(LIB_OBJ)
	$(CXX) $^ -o $@ $(LDLIBS)

build/vtd_tests: tests/test_main.cpp $(LIB_OBJ) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $^ -o $@ $(LDLIBS)

build:
	mkdir -p build

test: build/vtd_tests
	./build/vtd_tests

clean:
	rm -rf build

.PHONY: all test clean
