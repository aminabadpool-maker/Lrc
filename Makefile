CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -O3 -Iinclude
CORE_SRCS = src/lrc_core.c src/lrc_router.c src/lrc_http.c
APP_SRCS  = src/main.c $(CORE_SRCS)
BENCH_SRC = tests/bench_stress.c $(CORE_SRCS)
all: lrcd bench_stress
lrcd: $(APP_SRCS) include/lrc.h
	$(CC) $(CFLAGS) $(APP_SRCS) -o lrcd
bench_stress: $(BENCH_SRC) include/lrc.h
	$(CC) $(CFLAGS) $(BENCH_SRC) -o bench_stress
ubsan: CFLAGS = -std=c11 -Wall -Wextra -g -O1 -fsanitize=undefined -fno-omit-frame-pointer -Iinclude
ubsan: clean all
clean:
	rm -f lrcd bench_stress *.o
