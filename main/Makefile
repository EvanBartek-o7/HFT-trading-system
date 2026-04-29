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
	-I$(FILEWRITER_INC_DIR) \
	-I$(EVAL_INC_DIR) \
	-I$(ORDERENTRY_INC_DIR) \
	-I$(RISK_SYSTEM_INC_DIR) \
	-I$(STRATEGY_INC_DIR)

# Object files
OBJS := \
	$(BUILD_DIR)/main.o \
	$(BUILD_DIR)/orderBook.o \
	$(BUILD_DIR)/plo.o \
	$(BUILD_DIR)/dgram.o \
	$(BUILD_DIR)/data_handler.o \
	$(BUILD_DIR)/network.o \
	$(BUILD_DIR)/fileWriter.o \
	$(BUILD_DIR)/evaluation.o \
	$(BUILD_DIR)/oe_client.o \
	$(BUILD_DIR)/risk_system.o \
	$(BUILD_DIR)/track_exposure.o \
	$(BUILD_DIR)/track_PNL.o \
	$(BUILD_DIR)/update_position.o \
	$(BUILD_DIR)/strategy.o

BIN := $(BUILD_DIR)/trading_system

CLOSE_OBJS := \
	$(BUILD_DIR)/close_positions.o \
	$(BUILD_DIR)/oe_client.o \
	$(BUILD_DIR)/network.o \
	$(BUILD_DIR)/data_handler.o \
	$(BUILD_DIR)/orderBook.o \
	$(BUILD_DIR)/dgram.o \
	$(BUILD_DIR)/plo.o

CLOSE_BIN := $(BUILD_DIR)/close_positions

ARB_OBJS := \
	$(BUILD_DIR)/main_arb.o \
	$(BUILD_DIR)/orderBook.o \
	$(BUILD_DIR)/plo.o \
	$(BUILD_DIR)/dgram.o \
	$(BUILD_DIR)/data_handler.o \
	$(BUILD_DIR)/network.o \
	$(BUILD_DIR)/fileWriter.o \
	$(BUILD_DIR)/evaluation.o \
	$(BUILD_DIR)/oe_client.o \
	$(BUILD_DIR)/risk_system_arb.o \
	$(BUILD_DIR)/track_exposure.o \
	$(BUILD_DIR)/track_PNL.o \
	$(BUILD_DIR)/update_position.o \
	$(BUILD_DIR)/strategy_arb.o

ARB_BIN := $(BUILD_DIR)/trading_system_arb

.PHONY: all clean run run_live run_snapshot closepositions run_closepositions arb run_arb help

all: $(BIN)

closepositions: $(CLOSE_BIN)

arb: $(ARB_BIN)

$(CLOSE_BIN): $(CLOSE_OBJS) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(CLOSE_OBJS) $(LDFLAGS)

$(BIN): $(OBJS) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(ARB_BIN): $(ARB_OBJS) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# --------------------
# main
# --------------------
$(BUILD_DIR)/main.o: $(MAIN_SRC_DIR)/main.cpp $(MAIN_INC_DIR)/main.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(MAIN_SRC_DIR)/main.cpp

# --------------------
# main_arb
# --------------------
$(BUILD_DIR)/main_arb.o: $(MAIN_SRC_DIR)/main_arb.cpp $(MAIN_INC_DIR)/main_arb.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(MAIN_SRC_DIR)/main_arb.cpp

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
# DGRAM (from classes)
# --------------------
$(BUILD_DIR)/dgram.o: $(CLASSES_SRC_DIR)/dgram.cpp $(CLASSES_INC_DIR)/dgram.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(CLASSES_SRC_DIR)/dgram.cpp

# --------------------
# data handler
# --------------------
$(BUILD_DIR)/data_handler.o: $(DATA_HANDLER_SRC_DIR)/data_handler.cpp $(DATA_HANDLER_INC_DIR)/data_handler.hpp $(ORDERBOOK_INC_DIR)/orderBook.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(DATA_HANDLER_SRC_DIR)/data_handler.cpp

# --------------------
# network
# --------------------
$(BUILD_DIR)/network.o: $(NETWORK_SRC_DIR)/network.cpp $(NETWORK_INC_DIR)/network.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(NETWORK_SRC_DIR)/network.cpp

# --------------------
# file writer
# --------------------
$(BUILD_DIR)/fileWriter.o: $(FILEWRITER_SRC_DIR)/fileWriter.cpp $(FILEWRITER_INC_DIR)/fileWriter.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(FILEWRITER_SRC_DIR)/fileWriter.cpp

# --------------------
# evaluation
# --------------------
$(BUILD_DIR)/evaluation.o: $(EVAL_SRC_DIR)/evaluation.cpp $(EVAL_INC_DIR)/evaluation.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(EVAL_SRC_DIR)/evaluation.cpp

# --------------------
# order entry
# --------------------
$(BUILD_DIR)/oe_client.o: $(ORDERENTRY_SRC_DIR)/oe_client.cpp $(ORDERENTRY_INC_DIR)/oe_client.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(ORDERENTRY_SRC_DIR)/oe_client.cpp

# --------------------
# close positions
# --------------------
$(BUILD_DIR)/close_positions.o: $(MAIN_SRC_DIR)/close_positions.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(MAIN_SRC_DIR)/close_positions.cpp

# --------------------
# risk system
# --------------------
$(BUILD_DIR)/risk_system.o: $(RISK_SYSTEM_SRC_DIR)/risk_system.cpp $(RISK_SYSTEM_INC_DIR)/risk_system.hpp $(CLASSES_INC_DIR)/types.hpp $(RISK_SYSTEM_INC_DIR)/track_exposure.hpp $(RISK_SYSTEM_INC_DIR)/track_PNL.hpp $(RISK_SYSTEM_INC_DIR)/update_position.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(RISK_SYSTEM_SRC_DIR)/risk_system.cpp

# --------------------
# risk system arb
# --------------------
$(BUILD_DIR)/risk_system_arb.o: $(RISK_SYSTEM_SRC_DIR)/risk_system_arb.cpp $(RISK_SYSTEM_INC_DIR)/risk_system_arb.hpp $(CLASSES_INC_DIR)/types.hpp $(RISK_SYSTEM_INC_DIR)/track_exposure.hpp $(RISK_SYSTEM_INC_DIR)/track_PNL.hpp $(RISK_SYSTEM_INC_DIR)/update_position.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(RISK_SYSTEM_SRC_DIR)/risk_system_arb.cpp

# --------------------
# track exposure
# --------------------
$(BUILD_DIR)/track_exposure.o: $(RISK_SYSTEM_SRC_DIR)/track_exposure.cpp $(RISK_SYSTEM_INC_DIR)/track_exposure.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(RISK_SYSTEM_SRC_DIR)/track_exposure.cpp

# --------------------
# track PNL
# --------------------
$(BUILD_DIR)/track_PNL.o: $(RISK_SYSTEM_SRC_DIR)/track_PNL.cpp $(RISK_SYSTEM_INC_DIR)/track_PNL.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(RISK_SYSTEM_SRC_DIR)/track_PNL.cpp

# --------------------
# update position
# --------------------
$(BUILD_DIR)/update_position.o: $(RISK_SYSTEM_SRC_DIR)/update_position.cpp $(RISK_SYSTEM_INC_DIR)/update_position.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(RISK_SYSTEM_SRC_DIR)/update_position.cpp

# --------------------
# strategy
# --------------------
$(BUILD_DIR)/strategy.o: $(STRATEGY_SRC_DIR)/strategy.cpp $(STRATEGY_INC_DIR)/strategy.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(STRATEGY_SRC_DIR)/strategy.cpp

# --------------------
# strategy arb
# --------------------
$(BUILD_DIR)/strategy_arb.o: $(STRATEGY_SRC_DIR)/strategy_arb.cpp $(STRATEGY_INC_DIR)/strategy_arb.hpp $(CLASSES_INC_DIR)/types.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $(STRATEGY_SRC_DIR)/strategy_arb.cpp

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

run_closepositions: $(CLOSE_BIN)
	./$(CLOSE_BIN) $(LIVE_MCAST_IP) $(LIVE_MCAST_PORT) $(SNAPSHOT_MCAST_IP) $(SNAPSHOT_MCAST_PORT) $(LOCAL_INTERFACE)

run_arb: $(ARB_BIN)
	./$(ARB_BIN) $(LIVE_MCAST_IP) $(LIVE_MCAST_PORT) $(SNAPSHOT_MCAST_IP) $(SNAPSHOT_MCAST_PORT) $(LOCAL_INTERFACE)

help:
	@echo "Targets:"
	@echo "  all                - Build trading system"
	@echo "  closepositions     - Build close_positions utility"
	@echo "  arb                - Build arb trading system"
	@echo "  clean              - Remove build artifacts"
	@echo "  run                - Run trading system with both feeds"
	@echo "  run_live           - Run with live feed only"
	@echo "  run_snapshot       - Run with snapshot feed only"
	@echo "  run_closepositions - Run close_positions utility"
	@echo "  run_arb            - Run arb trading system with both feeds"
	@echo "  help               - Show this help"