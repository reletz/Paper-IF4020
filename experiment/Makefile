CXX ?= g++
CXXFLAGS := -std=c++17 -O3 -march=native -fopenmp -Wall -Wextra

run: experiment extra
	mkdir -p results
	./experiment | tee results/run.log
	./extra | tee results/extra.log

experiment: main.cpp cipher.hpp
	$(CXX) $(CXXFLAGS) -o $@ main.cpp

extra: extra.cpp cipher.hpp
	$(CXX) $(CXXFLAGS) -o $@ extra.cpp

clean:
	rm -f experiment extra
