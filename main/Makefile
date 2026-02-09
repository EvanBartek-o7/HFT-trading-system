CXX := clang++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -g
LDFLAGS :=

# Directories
CLASSES_DIR := ../classes
PARSER_DIR := ../mcast_parser
ORDERBOOK_DIR := ../orderBook
BUILD_DIR := build

# Multicast Configuration
LIVE_MCAST_IP := 239.0.0.1
LIVE_MCAST_PORT := 12345
SNAPSHOT_MCAST_IP := 239.0.0.2
SNAPSHOT_MCAST_PORT := 12346
LOCAL_INTERFACE := 192.168.13.12

# Source files
OBJS := $(BUILD_DIR)/main.o \
	$(BUILD_DIR)/orderBook.o \
	$(BUILD_DIR)/plo.o \
	$(BUILD_DIR)/mcast_parser.o

# Binary
BIN := $(BUILD_DIR)/trading_system

.PHONY: all clean run run_verbose run_live run_live_verbose run_snapshot run_snapshot_verbose help

all: $(BIN)

$(BIN): $(OBJS) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/main.o: main.cpp main.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -I$(PARSER_DIR) -I$(ORDERBOOK_DIR) -c -o $@ main.cpp

$(BUILD_DIR)/orderBook.o: $(ORDERBOOK_DIR)/orderBook.cpp $(ORDERBOOK_DIR)/orderBook.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -I$(PARSER_DIR) -c -o $@ $(ORDERBOOK_DIR)/orderBook.cpp

$(BUILD_DIR)/plo.o: $(CLASSES_DIR)/plo.cpp $(CLASSES_DIR)/plo.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c -o $@ $(CLASSES_DIR)/plo.cpp

$(BUILD_DIR)/mcast_parser.o: $(PARSER_DIR)/mcast_parser.cpp $(PARSER_DIR)/mcast_parser.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -c -o $@ $(PARSER_DIR)/mcast_parser.cpp

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

clean:
	rm -rf $(BUILD_DIR)

run: $(BIN)
	./$(BIN) $(LIVE_MCAST_IP) $(LIVE_MCAST_PORT) $(SNAPSHOT_MCAST_IP) $(SNAPSHOT_MCAST_PORT) $(LOCAL_INTERFACE)

run_verbose: $(BIN)
	./$(BIN) -v $(LIVE_MCAST_IP) $(LIVE_MCAST_PORT) $(SNAPSHOT_MCAST_IP) $(SNAPSHOT_MCAST_PORT) $(LOCAL_INTERFACE)

run_live: $(BIN)
	./$(BIN) $(LIVE_MCAST_IP) $(LIVE_MCAST_PORT) $(LOCAL_INTERFACE)

run_live_verbose: $(BIN)
	./$(BIN) -v $(LIVE_MCAST_IP) $(LIVE_MCAST_PORT) $(LOCAL_INTERFACE)

run_snapshot: $(BIN)
	./$(BIN) $(SNAPSHOT_MCAST_IP) $(SNAPSHOT_MCAST_PORT) $(LOCAL_INTERFACE)

run_snapshot_verbose: $(BIN)
	./$(BIN) -v $(SNAPSHOT_MCAST_IP) $(SNAPSHOT_MCAST_PORT) $(LOCAL_INTERFACE)

help:
	@echo "Available targets:"
	@echo "  all                  - Build the trading system"
	@echo "  clean                - Remove build artifacts"
	@echo "  run                  - Run with both feeds (normal mode)"
	@echo "  run_verbose          - Run with both feeds (verbose mode)"
	@echo "  run_live             - Run with live feed only (normal mode)"
	@echo "  run_live_verbose     - Run with live feed only (verbose mode)"
	@echo "  run_snapshot         - Run with snapshot feed only (normal mode)"
	@echo "  run_snapshot_verbose - Run with snapshot feed only (verbose mode)"
	@echo "  help                 - Show this help message"