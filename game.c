#include "game.h"
#include <string.h>
#include <stdlib.h>

static unsigned random_word(Game *g){
 unsigned x=g->rng; x^=x<<13; x^=x>>17; x^=x<<5; return g->rng=x;
}
static int cmp(const void *a,const void *b){return *(const int*)a-*(const int*)b;}
static void add(Hand *h,int c){h->c[h->n++]=c;qsort(h->c,h->n,sizeof(int),cmp);}
static int take(Hand *h,int i){
 int c=h->c[i]; --h->n; memmove(h->c+i,h->c+i+1,(h->n-i)*sizeof(int));return c;
}
void deal(Game *g){
 int n=g->seats,deck[48],length=n==4?24:48,at=0;
 g->dealer=(g->dealer+1)%n;g->round++;g->size=n==4?5:48/n;
 g->offers=g->played=g->alone=g->bid=0;g->caller=g->trump=-1;
 memset(g->hand,0,sizeof g->hand); memset(g->tricks,0,sizeof g->tricks);
 for(int i=0;i<length;i++)deck[i]=i%24;
 for(int i=length-1;i>0;i--){int j=random_word(g)%(i+1),v=deck[j];deck[j]=deck[i];deck[i]=v;}
 for(int k=0;k<g->size;k++)for(int p=1;p<=n;p++)add(&g->hand[(g->dealer+p)%n],deck[at++]);
 g->up=n==4?deck[at]:-1;g->turn=(g->dealer+1)%n;g->phase=BID;
}
void start(Game *g,int seats,unsigned seed){
 memset(g,0,sizeof *g);g->rng=seed?seed:1;g->seats=seats;g->dealer=random_word(g)%seats;deal(g);
}
static int suit(int c,int t){return t<4 && c%6==2 && c/6==(t^2)?t:c/6;}
static int power(int c,int t){
 if(suit(c,t)==t && t<4)return 16+(c%6==2?(c/6==t?7:6):c%6);
 return t==LOW?5-c%6:c%6;
}
int active(const Game *g,int p){return !g->alone || p==g->caller || (p%2!=g->caller%2);}
static int next(const Game *g,int p){
 do{p=(p+1)%g->seats;}while(!active(g,p));return p;
}
static void begin_play(Game *g){
 g->phase=PLAY;g->turn=g->seats==4?next(g,g->dealer):g->caller;
}
static void finish_bid(Game *g){
 if(g->caller<0){g->phase=REDEAL;return;}
 if(g->alone && g->seats>4){g->phase=GIFT;g->turn=g->caller;
 do{g->turn=(g->turn+1)%g->seats;}while(g->turn%2!=g->caller%2);return;}
 begin_play(g);
}
int bid(Game *g,int amount,int t,int solo){
 if(g->phase!=BID)return 0;
 if(amount){
  if(t<0 || t>(g->seats==4?3:LOW))return 0;
  if(g->seats==4){
   if((g->offers<4)!=(t==g->up/6))return 0;
  }else if(amount<=g->bid || amount>g->size+1)return 0;
  g->caller=g->turn;g->trump=t;g->bid=amount;g->alone=g->seats==4?solo:amount>g->size;
  if(g->seats==4){
   if(g->offers<4){g->phase=DEALER_DISCARD;g->turn=g->dealer;add(&g->hand[g->dealer],g->up);}
   else begin_play(g);
   return 1;
  }
 }
 g->offers++;
 if(g->alone || g->offers==(g->seats==4?8:g->seats))finish_bid(g);
 else g->turn=(g->turn+1)%g->seats;
 return 1;
}
int allowed(const Game *g,int i){
 const Hand *h=&g->hand[g->turn];
 if(i<0||i>=h->n)return 0;
 if(g->phase==GIFT||g->phase==DEALER_DISCARD||g->phase==BEST_DISCARD)return 1;
 if(g->phase!=PLAY)return 0;
 if(!g->played)return 1;
 int lead=suit(g->cards[0],g->trump);
 if(suit(h->c[i],g->trump)==lead)return 1;
 for(int j=0;j<h->n;j++)if(suit(h->c[j],g->trump)==lead)return 0;
 return 1;
}
static int strength(const Game *g,int c){
 return power(c,g->trump)+(suit(c,g->trump)==suit(g->cards[0],g->trump)?8:0);
}
/* Trump must beat even a led ace; comparisons keep the earlier duplicate. */
static int top(const Game *g){
 int best=0;for(int i=1;i<g->played;i++)if(strength(g,g->cards[i])>strength(g,g->cards[best]))best=i;
 return best;
}
int choose(Game *g,int i){
 if(!allowed(g,i))return 0;
 int p=g->turn,c=take(&g->hand[p],i);
 if(g->phase==DEALER_DISCARD){begin_play(g);return 1;}
 if(g->phase==GIFT){
  add(&g->hand[g->caller],c);
  do{g->turn=(g->turn+1)%g->seats;}while(g->turn%2!=g->caller%2);
  if(g->turn==g->caller)g->phase=BEST_DISCARD;
  return 1;
 }
 if(g->phase==BEST_DISCARD){if(g->hand[p].n==g->size)begin_play(g);return 1;}
 g->order[g->played]=p;g->cards[g->played++]=c;g->turn=next(g,p);
 if(g->turn==g->order[0]){g->winner=g->order[top(g)];g->phase=TRICK;}
 return 1;
}
void collect(Game *g){
 if(g->phase!=TRICK)return;
 g->tricks[g->winner%2]++;g->turn=g->winner;g->played=0;
 if(g->tricks[0]+g->tricks[1]<g->size){g->phase=PLAY;return;}
 int m=g->caller%2,t=g->tricks[m],goal=g->seats==4?10:54;
 g->delta[0]=g->delta[1]=0;
 if(g->seats==4){
  if(t<3)g->delta[1-m]=2;
  else g->delta[m]=t==5?(g->alone?4:2):1;
 }else{
  int target=g->alone?g->size:g->bid;
  g->delta[m]=t>=target?t:-target;
  if(g->alone)g->delta[m]+=t==target?8:-8;
  g->delta[1-m]=g->tricks[1-m];
 }
 g->score[0]+=g->delta[0];g->score[1]+=g->delta[1];g->phase=SUMMARY;
 if(g->score[m]>=goal || g->score[1-m]>=goal || g->score[m]<=-goal){
  g->phase=OVER;g->matchwinner=g->score[m]>=goal?m:1-m;
 }
}
void ai(Game *g){
 Hand *h=&g->hand[g->turn];int best=-1,value=-10000;
 if(g->phase==BID){
  for(int t=0;t<(g->seats==4?4:6);t++){
   if(g->seats==4 && ((g->offers<4)!=(g->up/6==t)))continue;
   int v=0;for(int i=0;i<h->n;i++){int p=power(h->c[i],t);v+=p>=22?8:p>=16?4:p==5?5:p==4?2:0;}
   if(v>value){best=t;value=v;}
  }
  if(g->seats==4)bid(g,value>=14, best,value>=29);
  else{int a=value/6;if(a>g->size)a=g->size;if(value>=g->size*8)a=g->size+1;bid(g,a>g->bid?a:0,best,0);}
  return;
 }
 for(int i=0;i<h->n;i++)if(allowed(g,i)){
  int c=h->c[i],p=power(c,g->trump),v=-p;
  if(g->phase==GIFT)v=p;
  if(g->phase==PLAY){
   if(!g->played)v=p;
   else{int j=top(g);if(g->order[j]%2!=g->turn%2 && strength(g,c)>strength(g,g->cards[j]))v+=50;}
  }
  if(v>value){value=v;best=i;}
 }
 if(best>=0)choose(g,best);
}
