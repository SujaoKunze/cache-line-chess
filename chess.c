#define _GNU_SOURCE
//Самоигра будет + замер циклов через RDTSC
#include<stdint.h>
#include<stdio.h>
#include<string.h>
#include<time.h>

// RDTSC & Thread Affinity
#ifdef _WIN32
    #include<windows.h>
    #include<intrin.h>
    static inline uint64_t rdtsc(void){
        return __rdtsc();
    }
    static void pin_to_core(int core){
        SetThreadAffinityMask(GetCurrentThread(), 1ULL << core);
    }
#else
    #include<sched.h>
    #include<x86intrin.h>
    static inline uint64_t rdtsc(void){
        return __rdtsc();
    }
    static void pin_to_core(int core){
        cpu_set_t s;
        CPU_ZERO(&s);
        CPU_SET(core, &s);
        sched_setaffinity(0, sizeof(s), &s);
    }
#endif

// Wall-clock timer
static double now_sec(void){
    #ifdef _WIN32
        LARGE_INTEGER freq, counter;
        QueryPerformanceCounter(&counter);
        QueryPerformanceFrequency(&freq);
        return (double)counter.QuadPart / (double)freq.QuadPart;
    #else
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
    #endif
}

// Figure
#define EMPTY 0
#define WHITE_PAWN 1
#define WHITE_KNIGHT 2
#define WHITE_BISHOP 3
#define WHITE_ROOK 4
#define WHITE_QUEEN 5
#define WHITE_KING 6

#define BLACK_PAWN 9
#define BLACK_KNIGHT 10
#define BLACK_BISHOP 11
#define BLACK_ROOK 12
#define BLACK_QUEEN 13
#define BLACK_KING 14

// Board
typedef struct{
    _Alignas(64) uint8_t sq[64]; // in one line board (64 bite)
} Board;

// Helpers
static inline int is_white(uint8_t white){
    return white>=1 && white<=6;
}
static inline int is_black(uint8_t black){
    return black>=9;
}
static inline int color(uint8_t piece){
    return is_black(piece) ? 1 : 0;
}
static inline int friendly(uint8_t piece, int side){
    return side==0 ? is_white(piece) : is_black(piece);
}
static inline uint8_t base(uint8_t weight){
    return (weight>8) ? weight-8 : weight;
}

static inline int enemy(uint8_t piece, int side){
    return side==0 ? is_black(piece) : is_white(piece);
}

// Cost of Figure
static const int VAL[15] = {
    0,100,300,360,500,900,20000,
    0,0,
    -100,-300,-360,-500,-900,-20000
};

static uint64_t g_nodes = 0; // nodes counter

// Started Position
static void board_reset(Board *board){
    memset(board->sq, 0, 64);

    // White
    board->sq[0]=WHITE_ROOK;
    board->sq[1]=WHITE_KNIGHT;
    board->sq[2]=WHITE_BISHOP;
    board->sq[3]=WHITE_QUEEN;
    board->sq[4]=WHITE_KING;
    board->sq[5]=WHITE_BISHOP;
    board->sq[6]=WHITE_KNIGHT;
    board->sq[7]=WHITE_ROOK;

    for(int i=8; i<16; i++){
        board->sq[i]=WHITE_PAWN;
    }

    // Black
    board->sq[56]=BLACK_ROOK;
    board->sq[57]=BLACK_KNIGHT;
    board->sq[58]=BLACK_BISHOP;
    board->sq[59]=BLACK_QUEEN;
    board->sq[60]=BLACK_KING;
    board->sq[61]=BLACK_BISHOP;
    board->sq[62]=BLACK_KNIGHT;
    board->sq[63]=BLACK_ROOK;

    for(int i=48; i<56; i++){
        board->sq[i]=BLACK_PAWN;
    }
}

// Move
typedef struct { uint8_t from, to, promo; } Move;

#define MAX_ML 256
typedef struct { Move move[MAX_ML]; int number; } MoveList;

static inline void push(MoveList *movelist, int from, int to, int promo){
    if(movelist->number < MAX_ML){
        movelist->move[movelist->number++] = (Move){(uint8_t)from, (uint8_t)to, (uint8_t)promo};
    }
}
// Movement generation
static void gen_movement(const Board *board, int side, MoveList *movelist){
    movelist->number = 0;

    static const int Knight[8][2] = {{-2, -1}, {2, 1}, {-2, 1}, {2, -1}, {-1, -2}, {1, 2}, {-1, 2}, {1, -2}};
    static const int Bishop[4][2] = {{1,1}, {-1,-1}, {-1,1}, {1,-1}};
    static const int Rook[4][2] = {{1,0}, {-1,0}, {0,1}, {0,-1}};
    static const int King[8][2] = {{1,0}, {-1,0}, {0,1}, {0,-1}, {1,1}, {-1,-1}, {-1,1}, {1,-1}};

    int direction = side == 0 ? 1 : -1;
    for(int sq=0; sq<64; sq++){
        uint8_t piece = board->sq[sq];
        
        if(!piece || color(piece) != side){
            continue;
        }

        uint8_t piecetype = base(piece);
        int row = sq/8, column = sq%8;

        // PAWN
        if(piecetype == WHITE_PAWN){
            int forward = sq + direction*8;

            if(forward>=0 && forward<64 && !board->sq[forward]){
                int promotion_queen = (forward/8 == 7 || forward/8 == 0) ? (side == 0 ? WHITE_QUEEN : BLACK_QUEEN) : 0;
                push(movelist, sq, forward, promotion_queen);
                
                if(!promotion_queen){
                    int start = (side==0)?1:6;
                    
                    if(row==start && !board->sq[sq + direction*16]){
                        push(movelist, sq, sq + direction*16, 0);
                    }
                }

            }

            for(int delta_column=-1; delta_column<=1; delta_column+=2){
                if(column + delta_column < 0 || column + delta_column > 7){
                    continue;
                }

                int capture = forward + delta_column;
                if(capture >= 0 && capture < 64 && enemy(board->sq[capture], side)){
                    int promotion_queen = (forward/8 == 7 || forward/8 == 0) ? (side == 0 ? WHITE_QUEEN : BLACK_QUEEN) : 0;
                    push(movelist, sq, capture, promotion_queen);
                }
            }

        }


        // KNIGHT
        else if(piecetype == WHITE_KNIGHT){
            for(int i=0; i < 8; i++) {
                int new_row = row + Knight[i][0], new_column = column + Knight[i][1];

                if(new_row < 0 || new_row > 7 || new_column < 0 || new_column > 7){
                    continue;
                }
                int destination = new_row*8 + new_column;
                if(!friendly(board->sq[destination], side)){
                    push(movelist, sq, destination, 0);
                }
            }
        }

        // BISHOP + QUEEN
        if(piecetype == WHITE_BISHOP || piecetype == WHITE_QUEEN) {
            for(int direction=0; direction < 4; direction++){
                int new_row = row + Bishop[direction][0], new_column = column + Bishop[direction][1];

                while(new_row>=0 && new_row<8 && new_column >= 0 && new_column <8){
                    int destination = new_row*8 + new_column;
                    if(friendly(board->sq[destination], side)){
                        break;
                    }

                    push(movelist,sq, destination, 0);
                    if(board->sq[destination]){
                        break;
                    }

                    new_row +=Bishop[direction][0];
                    new_column += Bishop[direction][1];
                }
            }
        }

        // ROOK + QUEEN
        if(piecetype ==WHITE_ROOK || piecetype ==WHITE_QUEEN){
            for(int direction=0; direction < 4; direction++){
                int new_row = row + Rook[direction][0], new_column = column + Rook[direction][1];

                while(new_row>=0 && new_row<8 && new_column >= 0 && new_column <8){
                    int destination = new_row*8 + new_column;
                    if(friendly(board->sq[destination], side)){
                        break;
                    }

                    push(movelist,sq, destination, 0);
                    if(board->sq[destination]){
                        break;
                    }

                    new_row +=Rook[direction][0];
                    new_column += Rook[direction][1];
                }

            }
        }

        // KING
        if(piecetype ==WHITE_KING){
            for(int direction=0; direction < 8; direction++){
                int new_row = row + King[direction][0], new_column = column + King[direction][1];
                if(new_row<0 || new_row > 7 || new_column < 0 || new_column>7){
                    continue;
                }

                int destination = new_row*8 + new_column;
                if(!friendly(board->sq[destination], side)){
                    push(movelist, sq, destination, 0);
                }
            }
        }
    }
}

static inline int evaluate(const Board *board){
    int score = 0;
    for(int i=0; i<64; i++){
        score += VAL[board->sq[i]];
    }
    return score;
}

static inline void make_move(Board *destination, const Board *source, Move move){
    memcpy(destination->sq, source->sq, 64);
    destination->sq[move.to] = move.promo ? move.promo : source ->sq[move.from];
    destination->sq[move.from] =EMPTY;
}

// KING ALIVE?
static inline int king_alive(const Board *board, int side){
    uint8_t king = side == 0 ? WHITE_KING : BLACK_KING;
    for(int i=0; i<64; i++){
        if(board->sq[i] == king){
            return 1;
        }
    }

    return 0;
}

static int minimax(Board *board, int depth, int side, int aplpha, int beta) {
    g_nodes++;
    if(depth == 0){
        return evaluate(board);
    }

    MoveList movelist;
    gen_movement(board, side, &movelist);
    if(movelist.number == 0){
        return side == 0 ? -9000 : 9000;
    }

    Board next;
    int best = side == 0 ? -99999 : 99999;

    for(int i=0; i < movelist.number; i++){
        make_move(&next, board, movelist.move[i]);

        if(!king_alive(&next, side^1)){
            return side == 0 ? 99999 : -99999;
        }

        int score = minimax(&next, depth-1, side^1, aplpha, beta);

        if(side==0){
            if(score > best){
                best = score;
            }
            if(best>aplpha){
                aplpha = best;
            }
        }
        else {
            if(score < best){
                best = score;
            }
            if(best < beta){
                beta = best;
            }
        }
        if(aplpha>= beta) {
            break;
        }
    }
    return best;
}

static Move best_move(Board *board, int side){
    MoveList moveline;
    gen_movement(board, side, &moveline);

    Move best_move = moveline.move[0];
    int best_score = side==0 ? -99999 : 99999;
    Board next;

    for(int i=0; i<moveline.number; i++){
        make_move(&next, board, moveline.move[i]);
        int score = minimax(&next, 2, side^1, -99999, 99999);
        if((side==0 && score>best_score) || (side==1 && score<best_score)) {
            best_score = score; 
            best_move = moveline.move[i];
        }
    }
    return best_move;
}

static void print_board(const Board *board, int game, int move_n){
    static const char SYM[15] = ".PNBRQKxxpnbrqk";
    printf("\n Game #%d  Move #%d\n", game, move_n);
    printf("  - - - - - - - - - - - \n");
    for(int r = 7; r>=0; r--){
        printf("%d │ ", r+1);
        for(int c=0; c<8; c++){
            char ch = SYM[board->sq[r*8+c]];
            printf("%c ", ch);
            
        }
        printf("|\n");
    }
    printf(" - - - - - - - - - - - - \n");
    printf("   a b c d e f g h\n");
}

static FILE *csv;
static void csv_open(void){
    csv = fopen("bench_results.csv", "w");
    if(csv) {
        fprintf(csv, "game,cycles_per_move,moves,result\n");
    }
}

static void csv_write(int game, uint64_t cpm, int moves, const char *res){
    if(csv){
        fprintf(csv, "%d,%llu,%d,%s\n", game, (unsigned long long)cpm, moves, res);
    }
}

int main(int argc, char **argv) {
    int bench = (argc > 1 && argv[1][0] == 'b');
    int TOTAL_GAMES = bench ? 5000 : 500;
    int MAX_MOVES_GAME = 80;

    if(!bench){
        printf("|- - - - - - - - - - - - - - - - - - - |\n");
        printf("|   CACHE-LINE CHESS SIMULATOR v1.1    |\n");
        printf("|- - - - - - - - - - - - - - - - - - - |\n");
        printf("|  режим: DEMO  (./chess_cache bench)  |\n");
        printf("|- - - - - - - - - - - - - - - - - - - |\n\n");
    }
    else {
        printf("|- - - - - - - - - - - - - - - - - - - |\n");
        printf("|   CACHE-LINE CHESS SIMULATOR v1.1    |\n");
        printf("|- - - - - - - - - - - - - - - - - - - |\n");
        printf("|  режим: BENCH — printf выключен      |\n");
        printf("|- - - - - - - - - - - - - - - - - - - |\n\n");
    }

    pin_to_core(0);
    if(!bench) {
        printf("Thread pinned to CPU core 0\n");
    }

    _Alignas(64) Board board;
    if(!bench){
        printf("[+] Board size   : %zu bytes (goal: 64)\n", sizeof(Board));
        printf("[+] Board address: %p\n", (void*)&board);
        printf("[+] Alignment    : addr %% 64 = %llu  %s\n\n", (unsigned long long)((uintptr_t)&board % 64), ((uintptr_t)&board % 64 == 0) ? "<- PERFECT" : "<- NOT aligned");
        
    }

    csv_open();

    uint64_t sum_cycles = 0, sum_moves = 0, cold_cpm = 0, warm_cpm = 0;
    g_nodes = 0;

    if(!bench){
        printf("Running %d self-play games (minimax depth 3) ...\n\n", TOTAL_GAMES);
    }

    // Start wall-clock
    double wall_t0 = now_sec();

    for(int g=1; g<=TOTAL_GAMES; g++){
        board_reset(&board);
        int side = 0, mc = 0, over = 0;

        uint64_t t0 = rdtsc();

        while(!over && mc < MAX_MOVES_GAME){
            Move move = best_move(&board, side);
            Board nxt;
            make_move(&nxt, &board, move);
            if(!king_alive(&nxt, side^1)){
                over = 1;
            }
            memcpy(board.sq, nxt.sq, 64);
            side ^= 1;
            mc++;
        }

        uint64_t t1 = rdtsc();
        uint64_t cyc = t1 - t0;
        uint64_t cpm = mc > 0 ? cyc / mc : cyc;

        sum_cycles += cyc;
        sum_moves += mc;

        const char *res = over ? (side==1 ? "WHITE":"BLACK") : "DRAW";

        if(!bench){
            if(g == 1){
                cold_cpm = cpm;
                printf("[ХОЛОДНЫЙ КЭШ] Игра %4d: %8llu цикл/ход   (%d ходов)\n", g, (unsigned long long)cpm, mc);
                print_board(&board, g, mc);
            }
            if(g == TOTAL_GAMES){
                warm_cpm = cpm;
                printf("\n[ГОРЯЧИЙ КЭШ]  Игра %4d: %8llu цикл/ход   (%d ходов)\n", g, (unsigned long long)cpm, mc);
            }
            if( g % 50 == 0 && g != 1 && g != TOTAL_GAMES){
                printf("  [прогресс]    Игра %4d: %8llu цикл/ход\n", g, (unsigned long long)cpm);
            }
        }
        else{
            if(g == 1){
                cold_cpm = cpm;
            }
            if(g == TOTAL_GAMES){
                warm_cpm = cpm;
            }
        }

        csv_write(g, cpm, mc, res);
    }

    double wall_t1 = now_sec();
    double elapsed = wall_t1 - wall_t0;
    double games_per_sec = elapsed > 0.0 ? (double)TOTAL_GAMES / elapsed : 0.0;
    double moves_per_sec = elapsed > 0.0 ? (double)sum_moves / elapsed : 0.0;
    double nodes_per_sec = elapsed > 0.0 ? (double)g_nodes / elapsed : 0.0;

    if(csv){
        fclose(csv);
    }

    uint64_t avg_cpm = sum_moves > 0 ? sum_cycles / sum_moves : 0;
    int w = bench ? 44 : 44; // ширина рамки 
    (void)w;

    printf("\n|- - - - - - - - - - - - - - - - - - - - |\n");
    printf("|           РЕЗУЛЬТАТЫ БЕНЧМАРКА           |\n");
    printf("|- - - - - - - - - - - - - - - - - - - - - |\n");
    printf("|  Режим          : %-22s  |\n", bench ? "BENCH (no printf)" : "DEMO");
    printf("|  Игр сыграно    : %-22d  |\n", TOTAL_GAMES);
    printf("|  Ходов всего    : %-22llu  |\n", (unsigned long long)sum_moves);
    printf("|  Узлов минимакс : %-22llu  |\n", (unsigned long long)g_nodes);
    printf("|- - - - - - - - - - - - - - - - - - - - -|\n");
    printf("|  Время всего    : %-19.3f сек  |\n", elapsed);
    printf("|  Партии/сек     : %-22.1f  |\n", games_per_sec);
    printf("|  Ходы/сек       : %-22.0f  |\n", moves_per_sec);
    printf("|  Узлы/сек       : %-22.0f  |\n", nodes_per_sec);
    printf("|- - - - - - - - - - - - - - - - - - - - |\n");
    printf("|  Цикл/ход (avg) : %-22llu  |\n", (unsigned long long)avg_cpm);
    printf("|  Холодный кэш   : %-22llu  |\n", (unsigned long long)cold_cpm);
    printf("|  Горячий кэш    : %-22llu  |\n", (unsigned long long)warm_cpm);
    if(warm_cpm > 0 && cold_cpm > 0){
        printf("|  Ускорение кэш  : %-19.2fx     |\n", (double)cold_cpm / (double)warm_cpm);

    }
    printf("|- - - - - - - - - - - - - - - - - - - |\n");
    printf("\nCSV-лог: bench_results.csv\n");

    return 0;

}
