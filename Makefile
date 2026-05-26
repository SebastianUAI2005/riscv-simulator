CXX      = g++
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -Wpedantic -I.
DBGFLAGS = -std=c++17 -g -O0 -Wall -DDEBUG -I.

SRC      = main.cpp
TEST_SRC = tests/test_all.cpp

TARGET   = riscv_sim
TEST_BIN = tests/run_tests

.PHONY: all clean test debug run

all: $(TARGET)

$(TARGET): $(SRC) include/*.hpp
	$(CXX) $(CXXFLAGS) -o $@ $(SRC)

$(TEST_BIN): $(TEST_SRC) include/*.hpp
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_SRC)

debug: $(SRC) include/*.hpp
	$(CXX) $(DBGFLAGS) -o $(TARGET)_debug $(SRC)

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(TARGET)
	./$(TARGET)

trace: $(TARGET)
	./$(TARGET) --trace

clean:
	rm -f $(TARGET) $(TARGET)_debug $(TEST_BIN)
