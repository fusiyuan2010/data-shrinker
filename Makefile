CFLAGS ?= -O3 -std=c11 -Wall -Wextra -Wpedantic
CXXFLAGS ?= -O3 -std=c++17 -Wall -Wextra -Wpedantic

shrinker: test.o Shrinker.o
	$(CXX) $(LDFLAGS) $^ -o $@

bench check: %: %.o Shrinker.o
	$(CXX) $(LDFLAGS) $^ -o $@

test.o bench.o check.o Shrinker.o: Shrinker.h

.PHONY: test clean
test: check
	./check

clean:
	$(RM) shrinker bench check *.o
