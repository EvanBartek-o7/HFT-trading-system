CXX := clang++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -g
LDFLAGS  :=
INCLUDES := -I../classes/include

# ── Sources ────────────────────────────────────────────────────────────────
CLIENT_SRC := oe_client.cpp
TEST_SRC   := oe_test.cpp
SHELL_SRC  := oe_shell.cpp

# ── Targets ────────────────────────────────────────────────────────────────
TEST_TARGET  := oe_test
SHELL_TARGET := oe_shell

.PHONY: all clean test shell

all: $(TEST_TARGET) $(SHELL_TARGET)

# ── Test binary ─────────────────────────────────────────────────────────────
$(TEST_TARGET): $(CLIENT_SRC) $(TEST_SRC)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -o $@ $^ $(LDFLAGS)

# ── Interactive shell binary ────────────────────────────────────────────────
$(SHELL_TARGET): $(CLIENT_SRC) $(SHELL_SRC)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -o $@ $^ $(LDFLAGS)

# Convenience targets
test: $(TEST_TARGET)
shell: $(SHELL_TARGET)

clean:
	rm -f $(TEST_TARGET) $(SHELL_TARGET)