# Name: Philip Marino
# Date: August 25, 2026
# Synopsis: Build rules for the RISC-V virtual machine. Test files include
#           the sources they exercise directly, so each test compiles as a
#           single translation unit. Compiles with warnings as errors, and
#           provides sanitizer targets for catching memory and
#           undefined-behavior bugs.

CXX       = g++
CXXFLAGS  = -std=c++17 -Wall -Wextra -Werror -g
ASANFLAGS = -fsanitize=undefined

SRC_DIR   = src
TEST_DIR  = tests
BUILD_DIR = build

TESTS = $(BUILD_DIR)/test_ram \
        $(BUILD_DIR)/test_util \
        $(BUILD_DIR)/test_register_file \
        $(BUILD_DIR)/test_config \
        $(BUILD_DIR)/test_config_file \
		$(BUILD_DIR)/test_command_line

all: $(TESTS)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/test_ram: $(TEST_DIR)/test_ram.cpp $(SRC_DIR)/ram.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_ram.cpp

$(BUILD_DIR)/test_util: $(TEST_DIR)/test_util.cpp $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_util.cpp

$(BUILD_DIR)/test_register_file: $(TEST_DIR)/test_register_file.cpp $(SRC_DIR)/register_file.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_register_file.cpp

$(BUILD_DIR)/test_config: $(TEST_DIR)/test_config.cpp $(SRC_DIR)/config.cpp $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_config.cpp

$(BUILD_DIR)/test_config_file: $(TEST_DIR)/test_config_file.cpp $(SRC_DIR)/config_file.cpp $(SRC_DIR)/config.cpp $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_config_file.cpp

$(BUILD_DIR)/test_command_line: $(TEST_DIR)/test_command_line.cpp $(SRC_DIR)/command_line.cpp $(SRC_DIR)/config.cpp $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_command_line.cpp

test: $(TESTS)
	./$(BUILD_DIR)/test_ram
	@echo
	./$(BUILD_DIR)/test_util
	@echo
	./$(BUILD_DIR)/test_register_file
	@echo
	./$(BUILD_DIR)/test_config
	@echo
	./$(BUILD_DIR)/test_config_file
	@echo
	./$(BUILD_DIR)/test_command_line

asan: | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_ram_asan $(TEST_DIR)/test_ram.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_util_asan $(TEST_DIR)/test_util.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_register_file_asan $(TEST_DIR)/test_register_file.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_config_asan $(TEST_DIR)/test_config.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_config_file_asan $(TEST_DIR)/test_config_file.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_command_line__asan $(TEST_DIR)/test_command_line.cpp

	./$(BUILD_DIR)/test_ram_asan
	@echo
	./$(BUILD_DIR)/test_util_asan
	@echo
	./$(BUILD_DIR)/test_register_file_asan
	@echo
	./$(BUILD_DIR)/test_config_asan
	@echo
	./$(BUILD_DIR)/test_config_file_asan
	@echo
	./$(BUILD_DIR)/test_command_line_asan

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all test asan clean