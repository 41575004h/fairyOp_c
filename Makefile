# Makefile - 4-person Pac-Man (Win32 / GDI). Team lead owns this file.
#
# Build:   mingw32-make        (or: make)
# Clean:   mingw32-make clean
#
# All member .c files live in src/. The lead integrates via src/main.c.

CC      := gcc
CFLAGS  := -std=c11 -Wall -O2
LDFLAGS := -lgdi32 -lwinmm

TARGET  := pacman.exe
SRC     := $(wildcard src/*.c)
OBJ     := $(SRC:.c=.o)

$(TARGET): $(OBJ)
	$(CC) $(OBJ) -o $@ $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	-del /Q src\*.o $(TARGET) 2>NUL

.PHONY: clean