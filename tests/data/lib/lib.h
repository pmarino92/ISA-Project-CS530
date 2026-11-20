#pragma once
#include <cstdint>

int printf(const char *format, ...);
int sprintf(char *buffer, const char *format, ...);
int snprintf(char *buffer, unsigned long count, const char *format, ...);

void puts(const char *);
void putchar(char);
char getchar(void);

void *memset(void *dst, char data, int size);
void *memcpy(void *dst, const void *src, int size);
void *memmove(void *_dst, const void *_src, int n);
int memcmp(const void *haystack, const void *needle, int size);
int atoi(const char *st);
int strcmp(const char *l, const char *r);
int strncmp(const char *left, const char *right, int n);
int strfindchr(const char *r, char t);
int strlen(const char *s);
char *strcpy(char *dest, const char *s);
char *strncpy(char *dest, const char *s, int n);
bool strstartswith(const char *src, const char *start);
bool strendswith(const char *src, const char *end);

int debug(int);

int start_hart(int hart, uintptr_t satp, uintptr_t pc, uintptr_t param);
extern "C" int stop_hart();

