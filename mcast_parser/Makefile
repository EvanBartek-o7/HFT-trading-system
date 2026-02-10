CXX := clang++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -g
LDFLAGS :=

CLASSES_DIR := ../classes
BUILD_DIR := build

OBJS := $(BUILD_DIR)/mcast_parser.o
TEST_OBJ := $(BUILD_DIR)/test_mcast_parser.o
TEST_BIN := $(BUILD_DIR)/test_mcast_parser

.PHONY: all clean test

all: test

test: $(TEST_BIN)
	./$(TEST_BIN)

$(TEST_BIN): $(OBJS) $(TEST_OBJ) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/mcast_parser.o: mcast_parser.cpp mcast_parser.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -c -o $@ mcast_parser.cpp

$(BUILD_DIR)/test_mcast_parser.o: test_mcast_parser.cpp mcast_parser.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -c -o $@ test_mcast_parser.cpp

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

clean:
	rm -rf $(BUILD_DIR)