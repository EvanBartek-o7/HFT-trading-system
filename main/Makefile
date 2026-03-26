CXX := clang++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -g
LDFLAGS :=

# Directory structure
CLASSES_INC_DIR := ../classes/include
CLASSES_SRC_DIR := ../classes/src
DATA_HANDLER_INC_DIR := ../data_handler/include
DATA_HANDLER_SRC_DIR := ../data_handler/src
ORDERBOOK_INC_DIR := ../classes/include
ORDERBOOK_SRC_DIR := ../classes/src
EVAL_INC_DIR := ../evaluation/include
EVAL_SRC_DIR := ../evaluation/src
ORDERENTRY_INC_DIR := ../orderEntry/include
ORDERENTRY_SRC_DIR := ../orderEntry/src
RISK_SYSTEM_INC_DIR := ../risk_system/include
RISK_SYSTEM_SRC_DIR := ../risk_system/src
STRATEGY_INC_DIR := ../strategy/include
STRATEGY_SRC_DIR := ../strategy/src
NETWORK_INC_DIR := ../network/include
NETWORK_SRC_DIR := ../network/src
MAIN_INC_DIR := include/
MAIN_SRC_DIR := src/
FILEWRITER_INC_DIR := include/
FILEWRITER_SRC_DIR := src/
BUILD_DIR := build

# Network parameters
LIVE_MCAST_IP := 239.0.0.1
LIVE_MCAST_PORT := 12345
SNAPSHOT_MCAST_IP := 239.0.0.2
SNAPSHOT_MCAST_PORT := 12345
LOCAL_INTERFACE := 192.168.13.12

# Include paths
INCLUDES := \
	-I$(CLASSES_INC_DIR) \
	-I$(DATA_HANDLER_INC_DIR) \
	-I$(NETWORK_INC_DIR) \
	-I$(MAIN_INC_DIR) \
	-I$(FILEWRITER_INC_DIR)

# Object files
OBJS := \
	$(BUILD_DIR)/main.o \
	$(BUILD_DIR)/orderBook.o \
	$(BUILD_DIR)/plo.o \
	$(BUILD_DIR)/dgram.o \
	$(BUILD_DIR)/data_handler.o \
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
$(BUILD_DIR)/main.o: $(MAIN_SRC_DIR)/main.cpp $(MAIN_INC_DIR)/main.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(MAIN_SRC_DIR)/main.cpp

# --------------------
# order book (from classes)
# --------------------
$(BUILD_DIR)/orderBook.o: $(ORDERBOOK_SRC_DIR)/orderBook.cpp $(ORDERBOOK_INC_DIR)/orderBook.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(ORDERBOOK_SRC_DIR)/orderBook.cpp

# --------------------
# PLO (from classes)
# --------------------
$(BUILD_DIR)/plo.o: $(CLASSES_SRC_DIR)/plo.cpp $(CLASSES_INC_DIR)/plo.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(CLASSES_SRC_DIR)/plo.cpp

# --------------------
# DGRAM (from classes) - new addition
# --------------------
$(BUILD_DIR)/dgram.o: $(CLASSES_SRC_DIR)/dgram.cpp $(CLASSES_INC_DIR)/dgram.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(CLASSES_SRC_DIR)/dgram.cpp

# --------------------
# data handler (renamed from mcast_parser)
# --------------------
$(BUILD_DIR)/data_handler.o: $(DATA_HANDLER_SRC_DIR)/data_handler.cpp $(DATA_HANDLER_INC_DIR)/data_handler.hpp $(ORDERBOOK_INC_DIR)/orderBook.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(DATA_HANDLER_SRC_DIR)/data_handler.cpp

# --------------------
# network
# --------------------
$(BUILD_DIR)/network.o: $(NETWORK_SRC_DIR)/network.cpp $(NETWORK_INC_DIR)/network.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(NETWORK_SRC_DIR)/network.cpp

# --------------------
# file writer (from main)
# --------------------
$(BUILD_DIR)/fileWriter.o: $(FILEWRITER_SRC_DIR)/fileWriter.cpp $(FILEWRITER_INC_DIR)/fileWriter.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(FILEWRITER_SRC_DIR)/fileWriter.cpp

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