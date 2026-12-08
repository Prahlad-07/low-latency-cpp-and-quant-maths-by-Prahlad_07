# ------------------------------------------------------------------------------
#  Advanced C++ for HFT / low latency
#  Author : prahlad_07
#  Log    : 11 Jan 2025 (created) | 07 Jun 2025 (tsan/asan targets) | 28 Dec 2025
#
#  make            build every example into build/
#  make run        build and run all of them in order
#  make 15         build and run one example by its number (any src/NN_*.cpp)
#                   01-23 = C++ / systems, 24-31 = maths
#  make tsan       build the concurrency examples with ThreadSanitizer and run
#  make asan       build everything with Address + UB sanitizers and run
#  make clean
# ------------------------------------------------------------------------------
CXX      ?= c++
CXXFLAGS ?= -std=c++23 -O2 -Wall -Wextra -pthread
INCLUDES := -Iinclude

SRCS := $(sort $(wildcard src/*.cpp))
BINS := $(patsubst src/%.cpp,build/%,$(SRCS))
HDRS := $(wildcard include/hft/*.hpp)

# Examples that use threads: the ones worth running under ThreadSanitizer.
TSAN_SRCS := $(wildcard src/04_*.cpp src/12_*.cpp src/14_*.cpp src/15_*.cpp \
                        src/16_*.cpp src/17_*.cpp src/21_*.cpp)

.PHONY: all run tsan asan clean

all: $(BINS)

build/%: src/%.cpp $(HDRS) | build
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< -o $@

build build/tsan build/asan:
	mkdir -p $@

run: all
	@for b in $(BINS); do echo; echo "=== $$b ==="; ./$$b || exit 1; done

# make 07  ->  builds and runs src/07_*.cpp
01 02 03 04 05 06 07 08 09 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30 31: all
	@for b in build/$@_*; do echo "=== $$b ==="; ./$$b; done

tsan: | build/tsan
	@for s in $(TSAN_SRCS); do \
		b=build/tsan/$$(basename $$s .cpp); echo; echo "=== $$b (tsan) ==="; \
		$(CXX) -std=c++23 -O1 -g -fsanitize=thread -pthread $(INCLUDES) $$s -o $$b && ./$$b || exit 1; \
	done

asan: | build/asan
	@for s in $(SRCS); do \
		b=build/asan/$$(basename $$s .cpp); echo; echo "=== $$b (asan+ubsan) ==="; \
		$(CXX) -std=c++23 -O1 -g -fsanitize=address,undefined -pthread $(INCLUDES) $$s -o $$b && ./$$b || exit 1; \
	done

clean:
	rm -rf build
