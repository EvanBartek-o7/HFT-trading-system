CXX      := clang++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -g
LDFLAGS  :=

INCLUDES := \
	-I include \
	-I ../classes/include \
	-I ../orderEntry \
	-I ../strategy/include

SRCS := \
	../classes/src/orderBook.cpp \
	../classes/src/plo.cpp \
	../classes/src/dgram.cpp \
	../orderEntry/oe_client.cpp \
	src/update_position.cpp \
	src/track_PNL.cpp \
	src/track_exposure.cpp \
	src/risk_system.cpp \
	../strategy/src/strategy.cpp \
	test_risk.cpp

TARGET := test_risk

.PHONY: all run run_live clean

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -o $@ $^ $(LDFLAGS)

run: $(TARGET)
	./$(TARGET)

run_live: $(TARGET)
	./$(TARGET) --live

clean:
	rm -f $(TARGET)
