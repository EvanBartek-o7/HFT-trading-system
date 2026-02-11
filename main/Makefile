CXX := clang++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -g
LDFLAGS :=

CLASSES_DIR := ../classes
PARSER_DIR := ../mcast_parser
ORDERBOOK_DIR := ../orderBook
NETWORK_DIR := ../network
BUILD_DIR := build

LIVE_MCAST_IP := 239.0.0.1
LIVE_MCAST_PORT := 12345
SNAPSHOT_MCAST_IP := 239.0.0.2
SNAPSHOT_MCAST_PORT := 12346
LOCAL_INTERFACE := 192.168.13.12

OBJS := $(BUILD_DIR)/main.o $(BUILD_DIR)/orderBook.o $(BUILD_DIR)/plo.o $(BUILD_DIR)/mcast_parser.o $(BUILD_DIR)/network.o
BIN := $(BUILD_DIR)/trading_system

.PHONY: all clean run run_live run_snapshot help

all: $(BIN)

$(BIN): $(OBJS) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/main.o: main.cpp main.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -I$(PARSER_DIR) -I$(ORDERBOOK_DIR) -I$(NETWORK_DIR) -c -o $@ main.cpp

$(BUILD_DIR)/orderBook.o: $(ORDERBOOK_DIR)/orderBook.cpp $(ORDERBOOK_DIR)/orderBook.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -I$(PARSER_DIR) -c -o $@ $(ORDERBOOK_DIR)/orderBook.cpp

$(BUILD_DIR)/plo.o: $(CLASSES_DIR)/plo.cpp $(CLASSES_DIR)/plo.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c -o $@ $(CLASSES_DIR)/plo.cpp

$(BUILD_DIR)/mcast_parser.o: $(PARSER_DIR)/mcast_parser.cpp $(PARSER_DIR)/mcast_parser.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -c -o $@ $(PARSER_DIR)/mcast_parser.cpp

$(BUILD_DIR)/network.o: $(NETWORK_DIR)/network.cpp $(NETWORK_DIR)/network.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c -o $@ $(NETWORK_DIR)/network.cpp

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

clean:
	rm -rf $(BUILD_DIR)

run: $(BIN)
	./$(BIN) $(LIVE_MCAST_IP) $(LIVE_MCAST_PORT) $(SNAPSHOT_MCAST_IP) $(SNAPSHOT_MCAST_PORT) $(LOCAL_INTERFACE)

run_live: $(BIN)
	./$(BIN) $(LIVE_MCAST_IP) $(LIVE_MCAST_PORT) $(LOCAL_INTERFACE)

run_snapshot: $(BIN)
	./$(BIN) $(SNAPSHOT_MCAST_IP) $(SNAPSHOT_MCAST_PORT) $(LOCAL_INTERFACE)

help:
	@echo "Targets: all clean run run_live run_snapshot help"
