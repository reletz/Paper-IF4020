CXX ?= g++
CXXFLAGS := -std=c++17 -O3 -march=native -fopenmp -Wall -Wextra

run: experiment
	mkdir -p results
	./experiment | tee results/run.log

experiment: main.cpp cipher.hpp
	$(CXX) $(CXXFLAGS) -o $@ main.cpp

clean:
	rm -f experiment
