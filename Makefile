# Makefile - Cache-Line Chess Simulator

CC = gcc
CFLAGS = -O3 -march=native -std=c11 -Wall -Wextra
TARGET = chess_cache
SRC = chess.c

.PHONY: all clean perf

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $<
	@echo ""
	@echo "+ Скомпилировано: ./$(TARGET)"
	@echo "  Флаги: $(CFLAGS)"
	@echo ""
	@size $(TARGET) || true

perf: $(TARGET)
	perf stat -e L1-icache-load-misses,L1-dcache-load-misses,\
cache-references,cache-misses,cycles,instructions \
	./$(TARGET)
objdump:
	objdump -d $(TARGET) | grep -c "^[0-9a-f]" || true

clean:
	rm -f $(TARGET) bench_results.csv
