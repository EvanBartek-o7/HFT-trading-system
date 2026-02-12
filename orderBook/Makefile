CXX := clang++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -g
LDFLAGS :=  -lgtest -lgtest_main -lpthread

# Directories
CLASSES_DIR := ../classes
PARSER_DIR := ../mcast_parser
BUILD_DIR := build

# Source files
OBJS := $(BUILD_DIR)/orderBook.o $(BUILD_DIR)/plo.o
OBJS_WITH_PARSER := $(OBJS) $(BUILD_DIR)/mcast_parser.o

# Tests
UNIT_TEST_OBJ := $(BUILD_DIR)/orderBookTest.o
UNIT_TEST_BIN := $(BUILD_DIR)/test_unit

#INTEGRATION_TEST_OBJ := $(BUILD_DIR)/orderBookIntegrationTest.o
#INTEGRATION_TEST_BIN := $(BUILD_DIR)/test_integration

.PHONY: all clean test unit #integration

all: unit #integration

test: unit #integration

unit: $(UNIT_TEST_BIN)
	./$(UNIT_TEST_BIN)

# integration: $(INTEGRATION_TEST_BIN)
# 	./$(INTEGRATION_TEST_BIN)

$(UNIT_TEST_BIN): $(OBJS) $(UNIT_TEST_OBJ) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# $(INTEGRATION_TEST_BIN): $(OBJS_WITH_PARSER) $(INTEGRATION_TEST_OBJ) | $(BUILD_DIR)
# 	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/orderBook.o: orderBook.cpp orderBook.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -I$(PARSER_DIR) -c -o $@ orderBook.cpp

$(BUILD_DIR)/plo.o: $(CLASSES_DIR)/plo.cpp $(CLASSES_DIR)/plo.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c -o $@ $(CLASSES_DIR)/plo.cpp

$(BUILD_DIR)/mcast_parser.o: $(PARSER_DIR)/mcast_parser.cpp $(PARSER_DIR)/mcast_parser.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -c -o $@ $(PARSER_DIR)/mcast_parser.cpp

$(BUILD_DIR)/orderBookTest.o: orderBookTest.cpp orderBook.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -c -o $@ orderBookTest.cpp

# $(BUILD_DIR)/orderBookIntegrationTest.o: orderBookIntegrationTest.cpp orderBook.hpp | $(BUILD_DIR)
# 	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -I$(PARSER_DIR) -c -o $@ orderBookIntegrationTest.cpp

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

clean:
	rm -rf $(BUILD_DIR)