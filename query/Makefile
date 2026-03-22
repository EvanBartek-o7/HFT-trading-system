# Makefile

# Compiler
CXX := clang++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra

# Target executable
TARGET := query

# Source files
SRC := query.cpp

# Default target
all: $(TARGET)

# Build the executable
$(TARGET): $(SRC)
	$(CXX) $(CXXFLAGS) -o $(TARGET) $(SRC)

# Clean build artifacts
clean:
	rm -f $(TARGET)

# Run the program
run: $(TARGET)
	./$(TARGET)
