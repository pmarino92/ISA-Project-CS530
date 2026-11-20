CROSS=riscv32-unknown-linux-gnu-
CC=gcc
CXX=g++
OBJCOPY=objcopy
CFLAGS=-O0 -T./lds.ld -I. -Wall -march=rv32imafd -mabi=ilp32d -static -nostdlib
LDFLAGS=-O0 -I. -march=rv32imafd -mabi=ilp32d -static -nostdlib
STARTFILES=start.S
SOURCES_CPP=$(wildcard *.cpp)
OBJS=$(patsubst %.cpp,%.o,$(SOURCES_CPP)) start.o
OUT=libtinyc.a

all: $(OUT)
	

$(OUT): $(OBJS) Makefile
	ar rcv $(OUT) $(OBJS)

%.o: %.cpp Makefile
	$(CROSS)$(CXX) $(CFLAGS) -o $@ -c $<

%.o: %.S Makefile
	$(CROSS)$(CXX) $(CFLAGS) -o $@ -c $<


.PHONY: clean

clean:
	rm -f $(OUT) $(OBJS)
