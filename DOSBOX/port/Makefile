CXX ?= c++
CXXFLAGS ?= -std=c++11 -O2 -Wall -Wextra -Werror
CPPFLAGS += -Iinclude

.PHONY: all test upstream-test upstream-freestanding upstream-runtime-test clean
all: test

build:
	mkdir -p build

build/guest_memory_test: core/guest_memory.cpp tests/guest_memory_test.cpp include/guest_memory.h | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) core/guest_memory.cpp tests/guest_memory_test.cpp -o $@

build/cpu_backend_test: core/cpu_backend.cpp tests/cpu_backend_test.cpp include/cpu_backend.h | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) core/cpu_backend.cpp tests/cpu_backend_test.cpp -o $@

test: build/guest_memory_test build/cpu_backend_test
	./build/guest_memory_test
	./build/cpu_backend_test

upstream-test:
	./build-upstream-8086.sh

upstream-freestanding:
	./build-freestanding-8086.sh

upstream-runtime-test:
	./build-upstream-runtime.sh

clean:
	rm -rf build
