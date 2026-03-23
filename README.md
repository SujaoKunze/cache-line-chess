# Cache-Line Chess Simulator

A compact chess benchmark written in C, where the board is stored in exactly 64 bytes - one CPU cache line.

## Features

- 64-byte board representation
- 64-byte alignment for cache-line experiments
- Self-play simulation with minimax
- RDTSC-based cycle measurements
- CSV benchmark logging

## Build

### Microsoft Visual C++ (VS 2022 Build Tools)

Open **x64 Native Tools Command Prompt for VS 2022** and run:

```bat
cl /O2 /std:c11 /W4 chess.c
chcp 65001
chess.exe