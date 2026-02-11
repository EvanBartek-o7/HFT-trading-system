CXX = clang++
CXXFLAGS = -std=c++17 -Wall -Wextra -Wpedantic -O2

# Test executable
TEST_OBJS = md_parse_test.o md_parser.o

# Default target
all: test

# Build the test executable
test: $(TEST_OBJS)
	$(CXX) $(CXXFLAGS) $(TEST_OBJS) -o md_parser_test

# Individual compilation rules
md_parser.o: md_parser.cpp md_parser.hpp
	$(CXX) $(CXXFLAGS) -c md_parser.cpp -o md_parser.o

md_parse_test.o: md_parse_test.cpp md_parser.hpp
	$(CXX) $(CXXFLAGS) -c md_parse_test.cpp -o md_parse_test.o

# Clean
clean:
	rm -f md_parser_test *.o

# Phony targets
.PHONY: all test clean