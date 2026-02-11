CXX = clang++
CXXFLAGS = -std=c++17 -Wall -Wextra -Wpedantic -O2
MCAST_PARSER_FLAGS = -I../mcast_parser -I../classes

# Paths
MCAST_DIR = ../mcast_parser

# Object files for mcast executable
MCAST_OBJS = mcast.o md_parser.o

# Object files for test executable
TEST_OBJS = md_parse_test.o md_parser.o $(MCAST_DIR)/mcast_parser.o

# Default target (build mcast executable)
all: mcast

# Build the main mcast executable
mcast: $(MCAST_OBJS)
	$(CXX) $(CXXFLAGS) $(MCAST_OBJS) -o mcast

# Build the test executable
test: $(TEST_OBJS)
	$(CXX) $(CXXFLAGS) $(MCAST_PARSER_FLAGS) $(TEST_OBJS) -o md_parser_test

# Individual compilation rules for mcast
mcast.o: mcast.cpp md_parser.hpp
	$(CXX) $(CXXFLAGS) -c mcast.cpp -o mcast.o

md_parser.o: md_parser.cpp md_parser.hpp
	$(CXX) $(CXXFLAGS) -c md_parser.cpp -o md_parser.o

# Individual compilation rules for test
md_parse_test.o: md_parse_test.cpp md_parser.hpp $(MCAST_DIR)/mcast_parser.hpp
	$(CXX) $(CXXFLAGS) $(MCAST_PARSER_FLAGS) -c md_parse_test.cpp -o md_parse_test.o

# Rule for mcast_parser in different directory
$(MCAST_DIR)/mcast_parser.o: $(MCAST_DIR)/mcast_parser.cpp $(MCAST_DIR)/mcast_parser.hpp
	$(CXX) $(CXXFLAGS) $(MCAST_PARSER_FLAGS) -c $(MCAST_DIR)/mcast_parser.cpp -o $(MCAST_DIR)/mcast_parser.o

# Run targets
run-mcast: mcast
	./mcast

run-test: test
	./md_parser_test

# Clean everything
clean:
	rm -f mcast md_parser_test *.o $(MCAST_DIR)/mcast_parser.o

# Phony targets
.PHONY: all mcast test run-mcast run-test clean