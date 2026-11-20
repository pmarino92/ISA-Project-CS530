# Name: Philip Marino
# Date: August 25, 2026
# Synopsis: Build rules for the RISC-V virtual machine. Test files include
#           the sources they exercise directly, so each test compiles as a
#           single translation unit. Compiles with warnings as errors, and
#           provides a sanitizer target for catching undefined behavior.

CXX       = g++
CXXFLAGS  = -std=c++20 -Wall -Wextra -Werror -g -pthread
ASANFLAGS = -fsanitize=undefined

SRC_DIR   = src
TEST_DIR  = tests
BUILD_DIR = build

TESTS = $(BUILD_DIR)/test_ram \
        $(BUILD_DIR)/test_util \
        $(BUILD_DIR)/test_register_file \
        $(BUILD_DIR)/test_csr \
        $(BUILD_DIR)/test_machine \
        $(BUILD_DIR)/test_config \
        $(BUILD_DIR)/test_config_file \
        $(BUILD_DIR)/test_command_line \
        $(BUILD_DIR)/test_resolve_config \
        $(BUILD_DIR)/test_elf \
        $(BUILD_DIR)/test_stdio_elf \
        $(BUILD_DIR)/test_branch_predictor \
        $(BUILD_DIR)/test_fetch \
        $(BUILD_DIR)/test_decode \
        $(BUILD_DIR)/test_execute \
        $(BUILD_DIR)/test_memory_stage \
        $(BUILD_DIR)/test_pipeline \
        $(BUILD_DIR)/test_cache \
        $(BUILD_DIR)/test_mmu \
        $(BUILD_DIR)/test_coherency \
		$(BUILD_DIR)/test_syscalls \
		$(BUILD_DIR)/test_threading

CONFIG_SOURCES = $(SRC_DIR)/resolve_config.cpp \
                 $(SRC_DIR)/config_convert.cpp \
                 $(SRC_DIR)/command_line.cpp \
                 $(SRC_DIR)/config_file.cpp \
                 $(SRC_DIR)/config.cpp \
                 $(SRC_DIR)/util.cpp

MEMORY_SOURCES = $(SRC_DIR)/cache.cpp \
                 $(SRC_DIR)/coherency.cpp \
                 $(SRC_DIR)/memory_seam.cpp \
                 $(SRC_DIR)/mmu.cpp

MACHINE_SOURCES = $(SRC_DIR)/machine.cpp \
                  $(SRC_DIR)/csr.cpp \
                  $(SRC_DIR)/ram.cpp \
                  $(SRC_DIR)/register_file.cpp \
                  $(SRC_DIR)/elf.cpp \
                  $(SRC_DIR)/config.cpp

PIPELINE_SOURCES = $(SRC_DIR)/pipeline.cpp \
                   $(SRC_DIR)/fetch.cpp \
                   $(SRC_DIR)/decode.cpp \
                   $(SRC_DIR)/execute.cpp \
                   $(SRC_DIR)/memory_stage.cpp \
                   $(SRC_DIR)/writeback_stage.cpp \
                   $(SRC_DIR)/branch_predictor.cpp \
                   $(SRC_DIR)/instruction.cpp

all: $(TESTS) $(BUILD_DIR)/vm

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/vm: $(SRC_DIR)/main.cpp $(PIPELINE_SOURCES) $(MEMORY_SOURCES) $(MACHINE_SOURCES) $(CONFIG_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC_DIR)/main.cpp

$(BUILD_DIR)/test_ram: $(TEST_DIR)/test_ram.cpp $(SRC_DIR)/ram.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_ram.cpp

$(BUILD_DIR)/test_util: $(TEST_DIR)/test_util.cpp $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_util.cpp

$(BUILD_DIR)/test_register_file: $(TEST_DIR)/test_register_file.cpp $(SRC_DIR)/register_file.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_register_file.cpp

$(BUILD_DIR)/test_csr: $(TEST_DIR)/test_csr.cpp $(SRC_DIR)/csr.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_csr.cpp

$(BUILD_DIR)/test_machine: $(TEST_DIR)/test_machine.cpp $(MEMORY_SOURCES) $(MACHINE_SOURCES) $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_machine.cpp

$(BUILD_DIR)/test_config: $(TEST_DIR)/test_config.cpp $(SRC_DIR)/config.cpp $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_config.cpp

$(BUILD_DIR)/test_config_file: $(TEST_DIR)/test_config_file.cpp $(SRC_DIR)/config_file.cpp $(SRC_DIR)/config.cpp $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_config_file.cpp

$(BUILD_DIR)/test_command_line: $(TEST_DIR)/test_command_line.cpp $(SRC_DIR)/command_line.cpp $(SRC_DIR)/config.cpp $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_command_line.cpp

$(BUILD_DIR)/test_resolve_config: $(TEST_DIR)/test_resolve_config.cpp $(CONFIG_SOURCES) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_resolve_config.cpp

$(BUILD_DIR)/test_elf: $(TEST_DIR)/test_elf.cpp $(SRC_DIR)/elf.cpp $(SRC_DIR)/ram.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_elf.cpp

$(BUILD_DIR)/test_stdio_elf: $(TEST_DIR)/test_stdio_elf.cpp $(SRC_DIR)/elf.cpp $(SRC_DIR)/ram.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_stdio_elf.cpp

$(BUILD_DIR)/test_branch_predictor: $(TEST_DIR)/test_branch_predictor.cpp $(SRC_DIR)/branch_predictor.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_branch_predictor.cpp

$(BUILD_DIR)/test_fetch: $(TEST_DIR)/test_fetch.cpp $(PIPELINE_SOURCES) $(MEMORY_SOURCES) $(MACHINE_SOURCES) $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_fetch.cpp

$(BUILD_DIR)/test_decode: $(TEST_DIR)/test_decode.cpp $(PIPELINE_SOURCES) $(MEMORY_SOURCES) $(MACHINE_SOURCES) $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_decode.cpp

$(BUILD_DIR)/test_execute: $(TEST_DIR)/test_execute.cpp $(PIPELINE_SOURCES) $(MEMORY_SOURCES) $(MACHINE_SOURCES) $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_execute.cpp

$(BUILD_DIR)/test_memory_stage: $(TEST_DIR)/test_memory_stage.cpp $(PIPELINE_SOURCES) $(MEMORY_SOURCES) $(MACHINE_SOURCES) $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_memory_stage.cpp

$(BUILD_DIR)/test_pipeline: $(TEST_DIR)/test_pipeline.cpp $(PIPELINE_SOURCES) $(MEMORY_SOURCES) $(MACHINE_SOURCES) $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_pipeline.cpp

$(BUILD_DIR)/test_cache: $(TEST_DIR)/test_cache.cpp $(SRC_DIR)/cache.cpp $(SRC_DIR)/config.cpp $(SRC_DIR)/ram.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_cache.cpp

$(BUILD_DIR)/test_mmu: $(TEST_DIR)/test_mmu.cpp $(MEMORY_SOURCES) $(SRC_DIR)/csr.cpp $(SRC_DIR)/config.cpp $(SRC_DIR)/ram.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_mmu.cpp

$(BUILD_DIR)/test_coherency: $(TEST_DIR)/test_coherency.cpp $(MEMORY_SOURCES) $(MACHINE_SOURCES) $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_coherency.cpp

$(BUILD_DIR)/test_syscalls: $(TEST_DIR)/test_syscalls.cpp $(PIPELINE_SOURCES) $(MEMORY_SOURCES) $(MACHINE_SOURCES) $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_syscalls.cpp

$(BUILD_DIR)/test_threading: $(TEST_DIR)/test_threading.cpp $(SRC_DIR)/threaded_machine.cpp $(PIPELINE_SOURCES) $(MEMORY_SOURCES) $(MACHINE_SOURCES) $(SRC_DIR)/util.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_DIR)/test_threading.cpp

vm: $(BUILD_DIR)/vm

test: $(TESTS)
	./$(BUILD_DIR)/test_ram
	@echo
	./$(BUILD_DIR)/test_util
	@echo
	./$(BUILD_DIR)/test_register_file
	@echo
	./$(BUILD_DIR)/test_csr
	@echo
	./$(BUILD_DIR)/test_machine
	@echo
	./$(BUILD_DIR)/test_config
	@echo
	./$(BUILD_DIR)/test_config_file
	@echo
	./$(BUILD_DIR)/test_command_line
	@echo
	./$(BUILD_DIR)/test_resolve_config
	@echo
	./$(BUILD_DIR)/test_elf
	@echo
	./$(BUILD_DIR)/test_stdio_elf
	@echo
	./$(BUILD_DIR)/test_branch_predictor
	@echo
	./$(BUILD_DIR)/test_fetch
	@echo
	./$(BUILD_DIR)/test_decode
	@echo
	./$(BUILD_DIR)/test_execute
	@echo
	./$(BUILD_DIR)/test_memory_stage
	@echo
	./$(BUILD_DIR)/test_pipeline
	@echo
	./$(BUILD_DIR)/test_cache
	@echo
	./$(BUILD_DIR)/test_mmu
	@echo
	./$(BUILD_DIR)/test_coherency
	@echo
	./$(BUILD_DIR)/test_syscalls
	@echo
	./$(BUILD_DIR)/test_threading

asan: | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_ram_asan $(TEST_DIR)/test_ram.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_util_asan $(TEST_DIR)/test_util.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_register_file_asan $(TEST_DIR)/test_register_file.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_csr_asan $(TEST_DIR)/test_csr.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_machine_asan $(TEST_DIR)/test_machine.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_config_asan $(TEST_DIR)/test_config.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_config_file_asan $(TEST_DIR)/test_config_file.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_command_line_asan $(TEST_DIR)/test_command_line.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_resolve_config_asan $(TEST_DIR)/test_resolve_config.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_elf_asan $(TEST_DIR)/test_elf.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_stdio_elf_asan $(TEST_DIR)/test_stdio_elf.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_branch_predictor_asan $(TEST_DIR)/test_branch_predictor.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_fetch_asan $(TEST_DIR)/test_fetch.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_decode_asan $(TEST_DIR)/test_decode.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_execute_asan $(TEST_DIR)/test_execute.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_memory_stage_asan $(TEST_DIR)/test_memory_stage.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_pipeline_asan $(TEST_DIR)/test_pipeline.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_cache_asan $(TEST_DIR)/test_cache.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_mmu_asan $(TEST_DIR)/test_mmu.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_coherency_asan $(TEST_DIR)/test_coherency.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_syscalls_asan $(TEST_DIR)/test_syscalls.cpp
	$(CXX) $(CXXFLAGS) $(ASANFLAGS) -o $(BUILD_DIR)/test_threading_asan $(TEST_DIR)/test_threading.cpp
	./$(BUILD_DIR)/test_ram_asan
	@echo
	./$(BUILD_DIR)/test_util_asan
	@echo
	./$(BUILD_DIR)/test_register_file_asan
	@echo
	./$(BUILD_DIR)/test_csr_asan
	@echo
	./$(BUILD_DIR)/test_machine_asan
	@echo
	./$(BUILD_DIR)/test_config_asan
	@echo
	./$(BUILD_DIR)/test_config_file_asan
	@echo
	./$(BUILD_DIR)/test_command_line_asan
	@echo
	./$(BUILD_DIR)/test_resolve_config_asan
	@echo
	./$(BUILD_DIR)/test_elf_asan
	@echo
	./$(BUILD_DIR)/test_stdio_elf_asan
	@echo
	./$(BUILD_DIR)/test_branch_predictor_asan
	@echo
	./$(BUILD_DIR)/test_fetch_asan
	@echo
	./$(BUILD_DIR)/test_decode_asan
	@echo
	./$(BUILD_DIR)/test_execute_asan
	@echo
	./$(BUILD_DIR)/test_memory_stage_asan
	@echo
	./$(BUILD_DIR)/test_pipeline_asan
	@echo
	./$(BUILD_DIR)/test_cache_asan
	@echo
	./$(BUILD_DIR)/test_mmu_asan
	@echo
	./$(BUILD_DIR)/test_coherency_asan
	@echo
	./$(BUILD_DIR)/test_syscalls_asan
	@echo
	./$(BUILD_DIR)/test_threading_asan

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all vm test asan clean