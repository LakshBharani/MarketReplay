CXX ?= c++
CXXFLAGS ?= -std=c++20 -O3 -DNDEBUG -Wall -Wextra -Wpedantic

.PHONY: all test bench clean sanitize
all: build/marketreplay
build/marketreplay: src/main.cpp src/book.hpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) src/main.cpp -o $@
test: all
	python3 tests/differential.py ./build/marketreplay
bench: all
	./build/marketreplay --benchmark
sanitize:
	mkdir -p build
	$(CXX) -std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer src/main.cpp -o build/marketreplay-sanitized
	python3 tests/differential.py ./build/marketreplay-sanitized
clean:
	rm -rf build
