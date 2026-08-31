# Name: Philip Marino
# Date: August 25, 2026
# Synopsis: Build rules for the RISC-V virtual machine. Test files include
#           the sources they exercise directly, so each test compiles as a
#           single translation unit. Compiles with warnings as errors, and
#           provides sanitizer targets for catching memory and
#           undefined-behavior bugs.

CXX      = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -Werror -g

SRC_DIR   = src
TEST_DIR  = tests
BUILD_DIR = build

TESTS = $(BUILD_DIR)/test_ram $(BUILD_DIR)/test_util $(BUILD_DIR)/test_register_file

all: $(TESTS)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/test_ram: $(TEST_DIR)/test_ram.cpp $(SRC_DIR)/ram.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_ram.cpp

$(BUILD_DIR)/test_util: $(TEST_DIR)/test_util.cpp $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_util.cpp

$(BUILD_DIR)/test_register_file: $(TEST_DIR)/test_register_file.cpp $(SRC_DIR)/register_file.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_register_file.cpp

test: $(TESTS)
	./$(BUILD_DIR)/test_ram
	@echo
	./$(BUILD_DIR)/test_util
	./$(BUILD_DIR)/test_register_file

asan: | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $(BUILD_DIR)/test_ram_asan $(TEST_DIR)/test_ram.cpp
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -o $(BUILD_DIR)/test_util_asan $(TEST_DIR)/test_util.cpp
	./$(BUILD_DIR)/test_ram_asan
	@echo
	./$(BUILD_DIR)/test_util_asan

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all test asan clean