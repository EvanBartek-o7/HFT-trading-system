CXX := clang++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -g
LDFLAGS :=

CLASSES_DIR := ../classes
PARSER_DIR := ../mcast_parser
ORDERBOOK_DIR := ../orderBook
NETWORK_DIR := ../network
FILEWRITER_DIR := fileWriter
BUILD_DIR := build

LIVE_MCAST_IP := 239.0.0.1
LIVE_MCAST_PORT := 12345
SNAPSHOT_MCAST_IP := 239.0.0.2
SNAPSHOT_MCAST_PORT := 12345
LOCAL_INTERFACE := 192.168.13.12

OBJS := \
	$(BUILD_DIR)/main.o \
	$(BUILD_DIR)/orderBook.o \
	$(BUILD_DIR)/plo.o \
	$(BUILD_DIR)/mcast_parser.o \
	$(BUILD_DIR)/network.o \
	$(BUILD_DIR)/fileWriter.o

BIN := $(BUILD_DIR)/trading_system

.PHONY: all clean run run_live run_snapshot help

all: $(BIN)

$(BIN): $(OBJS) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# --------------------
# main
# --------------------
$(BUILD_DIR)/main.o: main.cpp main.hpp $(CLASSES_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) \
		-I$(CLASSES_DIR) \
		-I$(PARSER_DIR) \
		-I$(ORDERBOOK_DIR) \
		-I$(NETWORK_DIR) \
		-I$(FILEWRITER_DIR) \
		-c -o $@ main.cpp

# --------------------
# order book
# --------------------
$(BUILD_DIR)/orderBook.o: $(ORDERBOOK_DIR)/orderBook.cpp $(ORDERBOOK_DIR)/orderBook.hpp $(CLASSES_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -I$(PARSER_DIR) -c -o $@ $(ORDERBOOK_DIR)/orderBook.cpp

# --------------------
# PLO
# --------------------
$(BUILD_DIR)/plo.o: $(CLASSES_DIR)/plo.cpp $(CLASSES_DIR)/plo.hpp $(CLASSES_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -c -o $@ $(CLASSES_DIR)/plo.cpp

# --------------------
# multicast parser
# --------------------
$(BUILD_DIR)/mcast_parser.o: $(PARSER_DIR)/mcast_parser.cpp $(PARSER_DIR)/mcast_parser.hpp $(ORDERBOOK_DIR)/orderBook.hpp $(CLASSES_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -I$(ORDERBOOK_DIR) -c -o $@ $(PARSER_DIR)/mcast_parser.cpp

# --------------------
# network
# --------------------
$(BUILD_DIR)/network.o: $(NETWORK_DIR)/network.cpp $(NETWORK_DIR)/network.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c -o $@ $(NETWORK_DIR)/network.cpp

# --------------------
# file writer
# --------------------
$(BUILD_DIR)/fileWriter.o: $(FILEWRITER_DIR)/fileWriter.cpp $(FILEWRITER_DIR)/fileWriter.hpp $(CLASSES_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(CLASSES_DIR) -I$(FILEWRITER_DIR) -c -o $@ $(FILEWRITER_DIR)/fileWriter.cpp

# --------------------
# build dir
# --------------------
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

clean:
	rm -rf $(BUILD_DIR)

# --------------------
# run targets
# --------------------
run: $(BIN)
	./$(BIN) $(LIVE_MCAST_IP) $(LIVE_MCAST_PORT) $(SNAPSHOT_MCAST_IP) $(SNAPSHOT_MCAST_PORT) $(LOCAL_INTERFACE)

run_live: $(BIN)
	./$(BIN) $(LIVE_MCAST_IP) $(LIVE_MCAST_PORT) $(LOCAL_INTERFACE)

run_snapshot: $(BIN)
	./$(BIN) $(SNAPSHOT_MCAST_IP) $(SNAPSHOT_MCAST_PORT) $(LOCAL_INTERFACE)

help:
	@echo "Targets:"
	@echo "  all          - Build trading system"
	@echo "  clean        - Remove build artifacts"
	@echo "  run          - Run with both feeds"
	@echo "  run_live     - Run with live feed only"
	@echo "  run_snapshot - Run with snapshot feed only"
	@echo "  help         - Show this help"