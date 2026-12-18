CC ?= clang
CFLAGS ?= -std=c11 -Wall -Wextra -O3 -Iinclude

SRCS = src/main.c
TARGET = lrcd

all: $(TARGET)

$(TARGET): $(SRCS) include/lrc.h
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET)

asan: CFLAGS = -std=c11 -Wall -Wextra -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude
asan: clean $(TARGET)

clean:
	rm -f $(TARGET)

.PHONY: all asan clean
