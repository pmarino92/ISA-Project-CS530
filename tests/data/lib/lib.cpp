#include "lib.h"
#include <cstdint>

char getchar() {
    char value;
    __asm__ volatile ("mv a7, %1\necall\nmv %0, a0" : "=r"(value) : "r"(2) : "a0", "a7");
    return value;
}

void putchar(char c) {
    __asm__ volatile ("mv a7, %0\nmv a0, %1\necall\n" : : "r"(1), "r"(c) : "a0", "a7");
}

void puts(const char *s) {
    while (*s) {
        putchar(*s++);
    }
}

void exit(int errcode) {
    __asm__ volatile ("li a7, 0\nmv a0, %0\necall\n" : : "r"(errcode) : "a7");
}

int debug(int v) {
    int ret;
    __asm__ volatile ("li a7, 3\nmv a0, %1\necall\n" : "=r"(ret) : "r"(v) : "a7");
    return ret;
}

int start_hart(int hart, uintptr_t satp, uintptr_t pc, uintptr_t parameter) {
    int ret;
    __asm__ volatile ("li a7, 4\nmv a0, %1\nmv a1, %2\nmv a2, %2\nmv a3, %3\necall\n" : "=r"(ret) : "r"(hart), "r"(pc), "r"(parameter) : "a0", "a1", "a2", "a3", "a7");
    return ret;
}

extern "C" int stop_hart() {
    int ret;
    __asm__ volatile ("li a7, 5\necall\n" : "=r"(ret) :: "a0", "a7");
    return ret;
}
