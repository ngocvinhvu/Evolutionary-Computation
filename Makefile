CXX ?= g++
CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra

all: bin/ils bin/memetic bin/msils bin/checker

bin/%: src/%.cpp src/toptw.hpp
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) -o $@ $<

clean:
	rm -rf bin

.PHONY: all clean
