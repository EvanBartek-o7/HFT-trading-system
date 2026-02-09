CXX := clang++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -g
LDFLAGS :=

# Directories
CLASSES_DIR := ../classes
PARSER_DIR := ../mcast_parser
BUILD_DIR := build

# Source files
OBJS := $(BUILD_DIR)/orderBook.o $(BUILD_DIR)/plo.o $(BUILD_DIR)/mcast_parser.o

# Test
TEST_OBJ := $(BUILD_DIR)/orderBookTest.o
TEST_BIN := $(BUILD_DIR)/test_orderbook

.PHONY: all clean test

all: test

test: $(TEST_BIN)
	./$(TEST_BIN)

$(TEST_BIN): $(OBJS) $(TEST_OBJ) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/orderBook.o: orderBook.cpp orderBook.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -I$(PARSER_DIR) -c -o $@ orderBook.cpp

$(BUILD_DIR)/plo.o: $(CLASSES_DIR)/plo.cpp $(CLASSES_DIR)/plo.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c -o $@ $(CLASSES_DIR)/plo.cpp

$(BUILD_DIR)/mcast_parser.o: $(PARSER_DIR)/mcast_parser.cpp $(PARSER_DIR)/mcast_parser.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -c -o $@ $(PARSER_DIR)/mcast_parser.cpp

$(BUILD_DIR)/orderBookTest.o: orderBookTest.cpp orderBook.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -I$(PARSER_DIR) -c -o $@ orderBookTest.cpp

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

clean:
	rm -rf $(BUILD_DIR)