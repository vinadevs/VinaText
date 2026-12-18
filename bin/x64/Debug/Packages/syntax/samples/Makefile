# Makefile sample
CXX ?= g++
CXXFLAGS = -O2 -Wall

all: demo

demo: main.o util.o
	$(CXX) $(CXXFLAGS) -o $@ $^

.PHONY: clean
clean:
	rm -f *.o demo
