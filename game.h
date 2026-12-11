#ifndef EUCHRE_GAME_H
#define EUCHRE_GAME_H
enum Phase { BID, DEALER_DISCARD, GIFT, BEST_DISCARD, PLAY, TRICK, SUMMARY, OVER, REDEAL };
enum { HIGH=4, LOW=5 };
typedef struct { int c[14], n; } Hand;
typedef struct {
 int seats, size, dealer, round, turn, caller, bid, trump, alone, up, offers;
 int played, order[8], cards[8], winner, tricks[2], score[2], delta[2], matchwinner;
 Hand hand[8]; enum Phase phase; unsigned rng;
} Game;
void start(Game*,int,unsigned);
void deal(Game*);
int bid(Game*,int,int,int);
int choose(Game*,int);
int allowed(const Game*,int);
int active(const Game*,int);
void collect(Game*);
void ai(Game*);
#endif
