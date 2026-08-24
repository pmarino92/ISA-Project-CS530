CXX      = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -Werror -g

SRC_DIR   = src
TEST_DIR  = tests
BUILD_DIR = build

SOURCES = $(SRC_DIR)/ram.cpp

all: $(BUILD_DIR)/test_ram

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/test_ram: $(TEST_DIR)/test_ram.cpp $(SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^

test: $(BUILD_DIR)/test_ram
	./$(BUILD_DIR)/test_ram

asan: $(TEST_DIR)/test_ram.cpp $(SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $(BUILD_DIR)/test_ram_asan $^
	./$(BUILD_DIR)/test_ram_asan

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all test asan clean