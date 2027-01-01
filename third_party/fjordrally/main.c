// Fjordrally - et originalt kartspill for RetroPie
#include "sprites.h"
#include "audio.h"
#include "input.h"
#define NK 8
#define LAPS 3
#define VMAX 4.5f
#define KR 13.f
typedef struct{float x,y,a,s,kx,ky,slip,steer,vis;int ch,human,idx,prog,item,itemt,roll,boost,spin,inv,shield,drift,dch,hop,resp,fin,ftime,rank,lapt,best,wrong;
  float lane,skill;int aiw,cnt,ski,burn,shk;float turbo,zoom;}Kart;
typedef struct{int t;float x,y,a;int life,own,idx,tgt;}Shot;
typedef struct{float x,y,z,vx,vy,vz;u32 c;int life;float r;}Part;
static Kart K[NK];static Shot shots[40];static Part parts[260];static int nk,rt,laps=LAPS,diff=1,auto_all;
enum{MODE_CUP,MODE_SINGLE,MODE_TIME};static int mode=MODE_SINGLE,players=1,pch[4]={0,1,2,3},pready[4],trk,cuprace,pts[NK],gained[NK];
static int besttime[4],bestlap[4];static char savepath[512];
#ifdef __EMSCRIPTEN__
static void load_save(void){for(int i=0;i<8;i++){int v=EM_ASM_INT({try{return parseInt(localStorage.getItem("fjordrally"+$0))||0}catch(e){return 0}},i);(i&1?bestlap:besttime)[i/2]=v;}}
static void save(void){if(auto_all)return;for(int i=0;i<8;i++)EM_ASM({try{localStorage.setItem("fjordrally"+$0,$1)}catch(e){}},i,(i&1?bestlap:besttime)[i/2]);}
#else
static void load_save(void){char*p=SDL_GetPrefPath("fjordrally","fjordrally");if(!p)return;snprintf(savepath,sizeof savepath,"%stider.txt",p);SDL_free(p);
  FILE*f=fopen(savepath,"r");if(f){for(int i=0;i<4;i++)if(fscanf(f,"%d %d",&besttime[i],&bestlap[i])!=2)break;fclose(f);}}
static void save(void){if(!savepath[0]||auto_all)return;FILE*f=fopen(savepath,"w");if(f){for(int i=0;i<4;i++)fprintf(f,"%d %d\n",besttime[i],bestlap[i]);fclose(f);}}
#endif
static float hear(float x,float y){float b=0;for(int i=0;i<nk;i++)if(K[i].human&&!auto_all){float v=1-hypotf(K[i].x-x,K[i].y-y)/500;if(v>b)b=v;}return b;}
static void puff(float x,float y,float z,u32 c,int n,float sp,float r){for(int i=0;i<260&&n;i++)if(!parts[i].life){n--;
  parts[i]=(Part){x+frnd()*6-3,y+frnd()*6-3,z,(frnd()-.5f)*sp,(frnd()-.5f)*sp,frnd()*sp*.6f+.2f,c,14+rnd()%14,r*(.6f+frnd()*.7f)};}}
static void race_init(int t,int nplayers,int count){track_load(t);nk=count;rt=-240;memset(shots,0,sizeof shots);memset(parts,0,sizeof parts);
  int used[NCH]={0};for(int p=0;p<nplayers;p++)used[pch[p]]=1;int c=0;
  for(int i=0;i<nk;i++){Kart*k=&K[i];memset(k,0,sizeof*k);int slot=nk-1-i;
    if(i<nplayers){k->human=1;k->ch=pch[i];}else{while(used[c%NCH]&&c<NCH)c++;k->ch=c%NCH;c++;}
    k->idx=wrapi(-5-slot*5);k->prog=k->idx-N;trackpos(k->idx,(slot&1?1:-1)*30,&k->x,&k->y);k->a=ca[k->idx];
    k->skill=.55f+.45f*((i*5)%8)/7.f;k->lane=(frnd()-.5f)*T->hw;k->rank=i+1;k->turbo=35;}}
static void hurt(Kart*k,int dur){if(k->inv||k->spin||k->resp)return;if(k->shield){k->shield=0;k->inv=60;sfx(S_SHIELD,hear(k->x,k->y));puff(k->x,k->y,14,0xff5f86e0,12,3,3);return;}
  k->spin=dur;k->shk=22;k->drift=0;k->dch=0;k->boost=0;k->s*=.3f;sfx(S_HIT,hear(k->x,k->y));puff(k->x,k->y,10,0xffffffff,12,3,3);}
static void shoot(int own,int t){Kart*k=&K[own];for(int i=0;i<40;i++)if(!shots[i].t){Shot*s=&shots[i];float d=t==I_HERRING?-32:30;
  *s=(Shot){t,k->x+cosf(k->a)*d,k->y+sinf(k->a)*d,k->a,t==I_HERRING?2400:t==I_SNOW?110:600,own,k->idx,-1};
  if(t==I_GULL)for(int j=0;j<nk;j++)if(K[j].rank==k->rank-1)s->tgt=j;sfx(S_THROW,hear(k->x,k->y));return;}}
static void use_item(int i){Kart*k=&K[i];if(!k->item||k->roll)return;int t=k->item;k->item=0;
  if(t==I_COFFEE){k->boost=95;sfx(S_BOOST,hear(k->x,k->y));}else if(t==I_SWEATER){k->shield=600;sfx(S_SHIELD,hear(k->x,k->y));}
  else if(t==I_WAFFLE){k->turbo=100;sfx(S_OK,hear(k->x,k->y));puff(k->x,k->y,14,0xffffc858,14,3,3);}
  else if(t==I_SKI){k->ski=420;sfx(S_BOOST,hear(k->x,k->y));}
  else if(t==I_SNOW3){shoot(i,I_SNOW);if(--k->cnt>0){k->item=t;k->aiw=35;}}
  else if(t==I_WIND){sfx(S_WIND,hear(k->x,k->y));for(int e=0;e<40;e++)for(int q=0;q<260;q++)if(!parts[q].life){float an=e*2*PI/40;parts[q]=(Part){k->x,k->y,8,cosf(an)*9,sinf(an)*9,.6f,e&1?0xffffffff:0xffb8e0ff,24,5};break;}
    for(int j=0;j<nk;j++)if(j!=i&&!K[j].resp){Kart*o=&K[j];float dx=o->x-k->x,dy=o->y-k->y,d=hypotf(dx,dy)+.1f;if(d<270){if(o->shield){o->shield=0;continue;}o->kx+=dx/d*4.5f;o->ky+=dy/d*4.5f;o->s*=.45f;o->boost=0;o->shk=16;}}}else shoot(i,t);}
static void give_item(Kart*k){static const u8 w[4][9]={{8,14,34,0,20,16,0,4,4},{18,18,12,12,8,10,8,6,8},{20,12,4,16,6,10,12,8,12},{26,2,0,20,4,12,12,8,16}};
  if(mode==MODE_TIME){k->item=I_COFFEE;k->roll=40;return;}
  int g=(k->rank-1)*4/(nk>1?nk:1),r=rnd()%100,i=0;while(i<8&&r>=w[g][i])r-=w[g][i++];k->item=i+1;k->cnt=3;k->roll=45;k->aiw=90+rnd()%200;}
static void ai(Kart*k,int*b,float*st){
  int la=11+k->s*2.2f;float lim=T->hw*.62f;if(rnd()%150==0)k->lane=(frnd()*2-1)*lim;
  float tl=k->lane-curv[wrapi(k->idx+la)]*-46;tl=clampf(tl,-lim,lim);float tx,ty;trackpos(k->idx+la,tl,&tx,&ty);
  for(int i=0;i<40;i++)if(shots[i].t==I_HERRING&&hypotf(shots[i].x-tx,shots[i].y-ty)<34&&k->skill>.7f)k->lane=k->lane>0?-lim*.6f:lim*.6f;
  float e=wrapa(atan2f(ty-k->y,tx-k->x)-k->a);*st=clampf(e*3.4f,-1,1);*b=B_GAS;
  float c=fabsf(e);if(c>.75f&&k->s>2.6f)*b=B_BRAKE;
  if((k->turbo>85||(k->burn&&k->turbo>8))&&fabsf(curv[wrapi(k->idx+14)])<.35f&&c<.3f)*b|=B_TURBO;
  if(k->item&&!k->roll&&--k->aiw<=0){int t=k->item,ok=1;if(t==I_COFFEE)ok=fabsf(curv[wrapi(k->idx+15)])<.3f;
    if(t==I_SNOW||t==I_SNOW3){ok=0;for(int i=0;i<nk;i++){float dx=K[i].x-k->x,dy=K[i].y-k->y,d=hypotf(dx,dy);if(d>20&&d<330&&fabsf(wrapa(atan2f(dy,dx)-k->a))<.1f)ok=1;}if(k->aiw<-500)ok=1;}
    if(ok)*b|=B_ITEM;}}
static void kart_step(int i,int b,int edge,float st){Kart*k=&K[i];const Char*C=&chars[k->ch];
  if(k->roll){k->roll--;if(k->human&&!auto_all){if(!k->roll)sfx(S_GOT,.9f);else if(k->roll%4==0)sfx(S_TICK,1);}}if(k->inv)k->inv--;if(k->shield)k->shield--;if(k->hop)k->hop--;if(k->ski)k->ski--;if(k->shk)k->shk--;
  {float z=(k->boost||k->burn)&&!k->spin?1:0;k->zoom+=(z-k->zoom)*.12f;}
  if(k->resp){k->resp--;if(k->resp==45){trackpos(k->idx,0,&k->x,&k->y);k->a=ca[k->idx];k->s=0;k->kx=k->ky=k->slip=0;k->drift=k->dch=0;}if(!k->resp)k->inv=90;return;}
  if(rt<0){if(k->human&&(b&B_GAS)){if(k->lapt<200)k->lapt++;}else k->lapt=0;
    if(rt==-1){if(k->human&&k->lapt>0){if(k->lapt<42){k->boost=60;sfx(S_BOOST,1);}else if(k->lapt>150)k->spin=50;}k->lapt=0;k->aiw=200+rnd()%200;}
    k->vis=st*.2f;return;}
  if(!k->fin)k->lapt++;
  int sf=surf(k->x,k->y);int off=sf==M_OUT||sf==M_ROUGH||sf==M_SHORE,ice=sf==M_ICE;if(k->ski)off=ice=0;
  if(sf==M_WATER&&!k->hop){k->resp=80;k->spin=0;k->boost=0;sfx(S_SPLASH,hear(k->x,k->y));puff(k->x,k->y,4,0xffd8f0ff,24,5,4);return;}
  if((sf==M_BOOST||sf==M_BOOST2)&&k->boost<45){k->boost=55;sfx(S_BOOST,hear(k->x,k->y));}
  float mx=VMAX*C->spd,ac=C->acc;
  if(!k->human||auto_all){static const float ds[3]={.86f,.945f,1.0f};float f=ds[diff]*(.955f+.06f*k->skill);if(auto_all)f=.93f+.06f*k->skill;
    int lead=-999999;for(int j=0;j<nk;j++)if(K[j].human&&!K[j].fin&&K[j].prog>lead)lead=K[j].prog;
    if(!auto_all&&lead>-99999){int d=k->prog-lead;if(d>45)f*=.95f;else if(d<-70)f*=1.045f;}mx*=f;}
  // turbo: fylles av kjoering, sladd og multer; brennes med egen knapp
  int wb=k->burn;k->burn=(b&B_TURBO)&&!k->spin&&k->s>.8f&&(k->turbo>12||(wb&&k->turbo>0));
  if(k->burn){k->turbo-=.62f;if(k->turbo<0)k->turbo=0;if(!wb)sfx(S_BOOST,hear(k->x,k->y)*.8f);if(!k->boost)k->boost=1;
    if(rt%2)puff(k->x-cosf(k->a)*19,k->y-sinf(k->a)*19,5,rnd()&1?0xff60d8ff:0xffe8fbff,1,1,3);}
  else if(k->s>2)k->turbo+=k->drift?.22f:.05f;
  if(k->turbo>100)k->turbo=100;
  if(k->ski){mx*=1.08f;if(rt%3==0)puff(k->x-cosf(k->a)*14,k->y-sinf(k->a)*14,2,0xffffffff,1,1.5f,3);}
  if(off&&!k->boost)mx*=.52f;if(k->boost){k->boost--;mx*=k->boost>10?1.38f:k->burn?1.30f:1.2f;ac=.09f;if(rt%2==0)puff(k->x-cosf(k->a)*18,k->y-sinf(k->a)*18,5,rnd()&1?0xffffc040:0xffff7030,1,1,3);}
  if(k->spin){k->spin--;k->s*=.95f;if(!k->spin){k->inv=80;}b=0;st=0;edge=0;}
  if(b&B_GAS&&!(b&B_BRAKE)){if(k->s<mx)k->s+=(mx-k->s)*ac+.006f;else k->s+=(mx-k->s)*(off?.07f:.03f);}
  else if(b&B_BRAKE){k->s-=k->s>0?.10f:.03f;if(k->s<-1.3f)k->s=-1.3f;}
  else{k->s*=.985f;if(k->s>mx)k->s+=(mx-k->s)*.05f;}
  if(k->boost&&k->s<mx)k->s+=(mx-k->s)*ac;
  // drift
  if((edge&B_DRIFT)&&!k->hop&&!k->spin){k->hop=14;if(k->human)sfx(S_HOP,.7f);}
  if(!k->drift&&(b&B_DRIFT)&&fabsf(st)>.3f&&k->s>2.5f&&!k->spin&&k->hop<6){k->drift=st>0?1:-1;k->dch=0;}
  if(k->drift&&(!(b&B_DRIFT)||k->s<1.8f||(off&&!k->boost))){if(k->dch>=75){k->boost=80;}else if(k->dch>=32){k->boost=45;}if(k->boost&&k->dch>=32)sfx(S_BOOST,hear(k->x,k->y)*.8f);k->drift=0;k->dch=0;}
  float sm=clampf(fabsf(k->s)/1.6f,0,1)*(1.15f-.25f*clampf(k->s/VMAX,0,1));
  k->steer+=(st-k->steer)*.28f;float turn=k->steer*.0325f*C->hnd;
  if(k->drift){turn=k->drift*(.026f+.017f*k->steer*k->drift)*C->hnd;k->dch+=(k->steer*k->drift>.2f)?2:1;
    if(rt%3==0){float sx=-cosf(k->a)*14,sy=-sinf(k->a)*14;u32 c=k->dch>=75?0xffff8a30:k->dch>=32?0xff58d0ff:0xffd8d8dc;
      puff(k->x+sx-sinf(k->a)*10*k->drift,k->y+sy+cosf(k->a)*10*k->drift,2,c,k->dch>=32?2:1,k->dch>=32?2.4f:1,3);}}
  if(k->s<0)turn=-turn;k->a=wrapa(k->a+turn*sm);
  // farten henger etter nesa: slip
  float grip=ice?.035f:k->drift?.075f:.22f;k->slip+=-turn*sm*(ice?.9f:.8f);k->slip*=1-grip;k->slip=clampf(k->slip,-.6f,.6f);
  float ma=k->a+k->slip,ox=k->x,oy=k->y;k->x+=cosf(ma)*k->s+k->kx;k->y+=sinf(ma)*k->s+k->ky;k->kx*=.86f;k->ky*=.86f;
  float tv=k->steer*.24f+(k->drift?k->drift*.42f:0);k->vis+=(tv-k->vis)*.2f;
  if(off&&fabsf(k->s)>1&&rt%4==0)puff(k->x-cosf(k->a)*14,k->y-sinf(k->a)*14,2,T->mat[sf],1,1.2f,3);
  // kant av verden og pynt
  if(k->x<20||k->y<20||k->x>MS-20||k->y>MS-20){k->x=clampf(k->x,20,MS-20);k->y=clampf(k->y,20,MS-20);k->s*=.9f;}
  for(int j=0;j<nobjs;j++){Obj*o=&objs[j];float r=KR-3+(o->t==O_CABIN?34:o->t==O_ROCK?15:o->t==O_LAMP?4:8),dx=k->x-o->x,dy=k->y-o->y,d=dx*dx+dy*dy;
    if(d<r*r&&d>.01f){d=sqrtf(d);k->x=o->x+dx/d*r;k->y=o->y+dy/d*r;if(k->s>1.4f){k->kx+=dx/d*2;k->ky+=dy/d*2;sfx(S_BUMP,hear(k->x,k->y));}k->s*=.8f;}}
  // naermeste punkt paa midtlinja, bare lokalt saa snarveier ikke teller
  int bi=0;float bd=1e12;for(int o=-22;o<=22;o++){int q=wrapi(k->idx+o);float dx=cx[q]-k->x,dy=cy[q]-k->y,d=dx*dx+dy*dy;if(d<bd){bd=d;bi=o;}}
  k->idx=wrapi(k->idx+bi);int old=k->prog;k->prog+=bi;bd=sqrtf(bd);
  if(T->wall&&bd>T->hw-9){float nx=(k->x-cx[k->idx])/bd,ny=(k->y-cy[k->idx])/bd,o=bd-(T->hw-9);k->x-=nx*o;k->y-=ny*o;
    if(k->s>2&&o>1.2f){k->kx-=nx*1.8f;k->ky-=ny*1.8f;k->s*=.94f;sfx(S_BUMP,hear(k->x,k->y));}else k->s*=.985f;}
  else if(bd>330){k->resp=70;return;}
  float hd=cosf(k->a-ca[k->idx]);k->wrong=(hd<-.4f&&k->s>1)?k->wrong+1:0;
  (void)ox;(void)oy;
  if(old>=0&&k->prog>=0&&k->prog/N>old/N&&!k->fin){int lap=k->prog/N;static int gate[NK][LAPS+2];(void)gate;
    if(lap<=laps&&lap>k->ftime){k->ftime=lap;if(!k->best||k->lapt<k->best)k->best=k->lapt;k->lapt=0;
      if(lap>=laps){k->fin=rt;if(k->human&&!auto_all){int r=1;for(int q=0;q<nk;q++)r+=K[q].fin&&&K[q]!=k;sfx(r<=3?S_WIN:S_LOSE,1);}}else if(k->human&&!auto_all){if(lap==laps-1){sfx(S_FINAL,1);music_rate=1.1f;}else sfx(S_LAP,1);}}}
  for(int j=0;j<ncrates;j++)if(!crates[j].t&&hypotf(crates[j].x-k->x,crates[j].y-k->y)<22){crates[j].t=200;sfx(S_BOX,hear(k->x,k->y));puff(k->x,k->y,12,0xffd89a50,8,3,2.5f);if(!k->item&&!k->fin)give_item(k);}
  for(int j=0;j<nberries;j++)if(!berries[j].t&&fabsf(berries[j].x-k->x)<18&&fabsf(berries[j].y-k->y)<18){berries[j].t=420;k->turbo=clampf(k->turbo+9,0,100);
    if(k->human&&!auto_all){float f=hz(76+(int)(k->turbo/9)%12);voice(1,f,f*1.02f,.26f,0,.002f,.12f,0);}puff(k->x,k->y,10,0xffffb040,4,2,2);}
  if(edge&B_ITEM)use_item(i);}
static void race_step(void){
  if(!auto_all){if(rt==-180||rt==-120||rt==-60)sfx(S_BEEP,1);if(rt==0)sfx(S_GO,1);}
  for(int i=0;i<nk;i++){Kart*k=&K[i];int b=0,e=0;float st=0;
    if(k->human&&!k->fin&&!auto_all){b=ctl[i].now;e=ctl[i].edge;st=ctl[i].steer;st=st*fabsf(st)*.35f+st*.65f;}
    else{ai(k,&b,&st);e=b&B_ITEM;}
    kart_step(i,b,e,st);}
  for(int i=0;i<nk;i++)for(int j=i+1;j<nk;j++){Kart*a=&K[i],*b=&K[j];if(a->resp||b->resp)continue;float dx=b->x-a->x,dy=b->y-a->y,d=dx*dx+dy*dy;
    if(d<4*KR*KR&&d>.01f){d=sqrtf(d);float p=(2*KR-d)/2;dx/=d;dy/=d;a->x-=dx*p;a->y-=dy*p;b->x+=dx*p;b->y+=dy*p;
      float rv=(cosf(a->a)*a->s-cosf(b->a)*b->s)*dx+(sinf(a->a)*a->s-sinf(b->a)*b->s)*dy;if(rv>0){float q=.35f+rv*.4f;a->kx-=dx*q;a->ky-=dy*q;b->kx+=dx*q;b->ky+=dy*q;if(rv>.6f)sfx(S_BUMP,hear(a->x,a->y));}}}
  for(int i=0;i<40;i++){Shot*s=&shots[i];if(!s->t)continue;if(--s->life<=0){s->t=0;continue;}
    if(s->t==I_SNOW){s->x+=cosf(s->a)*8.5f;s->y+=sinf(s->a)*8.5f;}
    if(s->t==I_GULL){int bo=0;float bd=1e12;for(int o=-3;o<25;o++){int q=wrapi(s->idx+o);float dx=cx[q]-s->x,dy=cy[q]-s->y,d=dx*dx+dy*dy;if(d<bd){bd=d;bo=o;}}s->idx=wrapi(s->idx+bo);
      float tx=cx[wrapi(s->idx+9)],ty=cy[wrapi(s->idx+9)];if(s->tgt>=0&&hypotf(K[s->tgt].x-s->x,K[s->tgt].y-s->y)<190){tx=K[s->tgt].x;ty=K[s->tgt].y;}
      s->a+=clampf(wrapa(atan2f(ty-s->y,tx-s->x)-s->a),-.14f,.14f);s->x+=cosf(s->a)*7;s->y+=sinf(s->a)*7;}
    for(int j=0;j<nk;j++)if((j!=s->own||s->t==I_HERRING)&&!K[j].resp&&!K[j].hop&&hypotf(K[j].x-s->x,K[j].y-s->y)<(s->t==I_HERRING?18:22)){hurt(&K[j],s->t==I_HERRING?45:62);s->t=0;break;}}
  for(int i=0;i<ncrates;i++)if(crates[i].t)crates[i].t--;for(int i=0;i<nberries;i++)if(berries[i].t)berries[i].t--;
  for(int i=0;i<260;i++)if(parts[i].life){Part*p=&parts[i];p->life--;p->x+=p->vx;p->y+=p->vy;p->z+=p->vz;p->vz-=.08f;if(p->z<0)p->z=0;}
  for(int i=0;i<nk;i++){int r=1;for(int j=0;j<nk;j++)if(j!=i){Kart*a=&K[i],*b=&K[j];
      if(a->fin?(b->fin&&(b->fin<a->fin||(b->fin==a->fin&&j<i))):(b->fin||b->prog>a->prog||(b->prog==a->prog&&j<i)))r++;}K[i].rank=r;}
  rt++;}

// ---------- tegning ----------
typedef struct{float x,y,a;}Cam;static Cam cam[4];
static void cam_follow(int p,int snap){Kart*k=&K[p];float t=k->a+k->slip*.5f;if(k->fin&&k->human&&!auto_all)t+=2.6f*clampf((rt-k->fin)/90.f,0,1);
  if(snap)cam[p].a=t;else cam[p].a=wrapa(cam[p].a+wrapa(t-cam[p].a)*.13f);cam[p].x=k->x-cosf(cam[p].a)*95;cam[p].y=k->y-sinf(cam[p].a)*95;}
typedef struct{float z,sx;int kind,i;}Item;
static int icmp(const void*a,const void*b){float d=((Item*)b)->z-((Item*)a)->z;return d>0?1:d<0?-1:0;}
static void draw_world(View v,Cam c,int me){
  int big=v.h>200;float f=big?240:(v.w>300?138:126),ht=big?48:46;int hy=big?84:(int)(v.h*.32f);if(me>=0&&me<nk){f*=1-.2f*K[me].zoom;if(K[me].shk)hy+=(rt&2?1:-1)*(1+K[me].shk/(big?5:9));}float ch=cosf(c.a),sh=sinf(c.a);
  float ang0=c.a-atanf(v.w/2/f),span=2*atanf(v.w/2/f);int bs=(int)(ang0/(2*PI)*BGW*65536.0/1.0>=0?ang0/(2*PI)*BGW*256:ang0/(2*PI)*BGW*256)+BGW*256,bd=span/(2*PI)*BGW*256/v.w;
  for(int y=0;y<hy;y++){int by=BGH-hy+y;if(by<0)by=0;const u32*r=bg[by];u32*d=fb+(v.y+y)*W+v.x;int u=bs;for(int x=0;x<v.w;x++,u+=bd)d[x]=r[(u>>8)&(BGW-1)];}
  static u32 lp[256];
  for(int y=hy;y<v.h;y++){float Z=f*ht/(y-hy+.6f);int fg=clampf((Z-260)/1500*256,0,225);
    for(int i=0;i<M_N*8;i++)lp[i]=fg?mix(pal[i],T->fog,fg):pal[i];
    float sc=Z/f;float x0=c.x+ch*Z+sh*sc*v.w/2,y0=c.y+sh*Z-ch*sc*v.w/2;
    if(fabsf(x0)>30000||fabsf(y0)>30000){u32 q=mix(T->mat[T->wall?M_WATER:M_OUT],T->fog,fg);for(int x=0;x<v.w;x++)fb[(v.y+y)*W+v.x+x]=q;continue;}
    int u=x0*65536,w=y0*65536,du=-sh*sc*65536,dw=ch*sc*65536;u32*d=fb+(v.y+y)*W+v.x,oc=lp[(T->wall?M_WATER:M_OUT)*8+1];
    for(int x=0;x<v.w;x++,u+=du,w+=dw){if(((u32)u|(u32)w)>>27)d[x]=oc;else d[x]=lp[map[(w>>16)*MS+(u>>16)]];}}
  static Item it[640];int n=0;
#define PUT(X,Y,KK,II) do{float dx=(X)-c.x,dy=(Y)-c.y,z=dx*ch+dy*sh;if(z>22&&z<1700&&n<640){float s=v.w/2+(-dx*sh+dy*ch)*f/z;if(s>-160&&s<v.w+160)it[n++]=(Item){z,s,KK,II};}}while(0)
  for(int i=0;i<nobjs;i++)PUT(objs[i].x,objs[i].y,0,i);
  for(int i=0;i<ncrates;i++)if(!crates[i].t)PUT(crates[i].x,crates[i].y,1,i);
  for(int i=0;i<nberries;i++)if(!berries[i].t)PUT(berries[i].x,berries[i].y,5,i);
  for(int i=0;i<nk;i++){if(i!=me&&hypotf(K[i].x-c.x,K[i].y-c.y)<62)continue;PUT(K[i].x,K[i].y,2,i);}
  for(int i=0;i<40;i++)if(shots[i].t)PUT(shots[i].x,shots[i].y,3,i);
  for(int i=0;i<260;i++)if(parts[i].life)PUT(parts[i].x,parts[i].y,4,i);
  qsort(it,n,sizeof*it,icmp);
  for(int q=0;q<n;q++){Item*t=&it[q];float p=f/t->z,gy=hy+ht*p;int fg=clampf((t->z-260)/1500*256,0,225);
    float shw=0;if(t->kind==1)shw=10;if(t->kind==2&&!K[t->i].resp)shw=16;if(t->kind==3)shw=9;if(t->kind==5)shw=5;
    if(shw>0){int rx=shw*p,ry=shw*p*.42f+1;for(int y=-ry;y<=ry;y++){int yy=gy+y;if(yy<hy||yy>=v.h)continue;int w=rx*sqrtf(1-(float)y*y/(ry*ry));for(int x=-w;x<=w;x++){int xx=t->sx+x;if(xx>=0&&xx<v.w){u32*d=&fb[(v.y+yy)*W+v.x+xx];*d=mix(*d,0xff101828,95);}}}}
    if(t->kind==0){Spr*s=&objspr[objs[t->i].t];blit(&v,s,t->sx,gy,p/s->ppu,t->i&1,fg,T->fog);}
    else if(t->kind==1){Spr*s=&cratespr[(rt+t->i*5+600)/5%6];blit(&v,s,t->sx,gy-(4+2.5f*sinf(rt*.08f+t->i))*p,p/s->ppu,0,fg,T->fog);}
    else if(t->kind==5)blit(&v,&berryspr,t->sx,gy-(3+2*sinf(rt*.1f+t->i))*p,p/berryspr.ppu,0,fg,T->fog);
    else if(t->kind==2){Kart*k=&K[t->i];float yo=k->hop?sinf(k->hop/14.f*PI)*9:0;
      if(k->resp){if(k->resp>45)yo=-4-(80-k->resp)*1.0f;else yo=k->resp*1.2f;if(k->resp>45&&k->resp<62)continue;}
      if(k->inv&&(k->inv/3)&1&&!k->resp)continue;
      float a=wrapa(c.a-k->a-k->vis-(k->spin?k->spin*.28f:0));int m=a<0,fr=fabsf(a)*12/PI+.5f;if(fr>12)fr=12;
      Spr*s=&kart[k->ch][fr];float jit=(k->s>1&&(rt>>1)&1)?.5f:0;blit(&v,s,t->sx,gy-(yo+jit)*p,p/s->ppu,m,fg,T->fog);
      if(k->shield&&(k->shield>90||(k->shield/6)&1))for(int e=0;e<14;e++){float an=e*2*PI/14+rt*.09f;int X=t->sx+cosf(an)*21*p,Y=gy-(15+sinf(an)*17)*p,z=1+p*.9f;
          for(int yy=0;yy<z;yy++)for(int xx=0;xx<z;xx++)if(X+xx>=0&&X+xx<v.w&&Y+yy>=0&&Y+yy<v.h)fb[(v.y+Y+yy)*W+v.x+X+xx]=e&1?0xff6f9cff:0xfff6f4ea;}
      if(k->human&&t->i!=me&&players>1&&!auto_all&&t->z<600){char b[4]={'P','1'+t->i,0};int X=v.x+t->sx,Y=v.y+gy-44*p;if(X>v.x+10&&X<v.x+v.w-10&&Y>v.y&&Y<v.y+v.h-8)textc(X,Y,1,0xffffe060,b);}}
    else if(t->kind==3){Shot*s=&shots[t->i];if(s->t==I_GULL){float a=wrapa(c.a-s->a);int fr=fabsf(a)*12/PI+.5f;if(fr>12)fr=12;blit(&v,&gullspr[fr],t->sx,gy-(12+3*sinf(rt*.3f))*p,p/gullspr[0].ppu,a<0,fg,T->fog);}
      else blit(&v,&isp[s->t],t->sx,gy,p/isp[s->t].ppu*(s->t==I_SNOW?.9f:.8f),s->t==I_SNOW&&(rt>>2)&1,fg,T->fog);}
    else{Part*r=&parts[t->i];int z=r->r*p*(.5f+r->life/28.f);if(z<1)z=1;if(z>18)z=18;int X=t->sx-z/2,Y=gy-r->z*p-z;for(int y=0;y<z;y++)for(int x=0;x<z;x++)if(X+x>=0&&X+x<v.w&&Y+y>=0&&Y+y<v.h){u32*d=&fb[(v.y+Y+y)*W+v.x+X+x];*d=mix(*d,r->c,210);}}}}
static char*tstr(int t){static char b[4][24];static int i;i=(i+1)&3;if(!t)return strcpy(b[i],"-:--.--");snprintf(b[i],24,"%d:%02d.%02d",t/3600,t/60%60,t%60*100/60);return b[i];}
static void itembox(int x,int y,Kart*k){rect_a(x,y,34,34,0xff10182c,150);frame(x,y,34,34,0xfff4f1e6);frame(x+1,y+1,32,32,0xffe8a030);
  int t=k->roll?1+(k->roll/4)%(I_N-1):k->item;if(!t)return;View v={x+2,y+2,30,30};blit(&v,&isp[t],15,26,.68f,0,0,0);if(t==I_SNOW3&&!k->roll){char b[4]={'X','0'+k->cnt,0};text(x+20,y+24,1,0xffffffff,b);}}
static void minimap(int x,int y){for(int j=0;j<64;j++)for(int i=0;i<64;i++){u32 c=mini[j*64+i];if(c)fb[(y+j)*W+x+i]=mix(fb[(y+j)*W+x+i],c,190);}
  for(int q=nk-1;q>=0;q--){int X=x+K[q].x/32,Y=y+K[q].y/32,h=K[q].human;rect(X-1-h,Y-1-h,3+2*h,3+2*h,h?0xffffffff:0xff10141f);rect(X-h,Y-h,1+2*h,1+2*h,chars[K[q].ch].body);}}
static void hud(View v,int p){Kart*k=&K[p];char b[40];int big=v.h>200;static const u32 rc[8]={0xffffd23e,0xffe4e8f0,0xffe89a5a,0xffffffff,0xffffffff,0xffffffff,0xffffffff,0xffffffff};
  int L=k->prog<0?1:k->prog/N+1;if(L>laps)L=laps;
  if(nk>1&&!k->fin){snprintf(b,40,"%d.",k->rank);text(v.x+8,v.y+v.h-(big?40:24),big?5:3,rc[k->rank-1],b);}
  snprintf(b,40,"RUNDE %d/%d",L,laps);text(v.x+8,v.y+7,1,0xffffffff,b);
  if(big){text(v.x+8,v.y+18,1,0xffffe08a,tstr(k->fin?k->fin:rt>0?rt:0));if(mode==MODE_TIME){text(v.x+8,v.y+29,1,0xffb8c8e0,"BESTE");text(v.x+44,v.y+29,1,0xffb8c8e0,tstr(besttime[trk]));}}
  if(k->zoom>.25f)for(int i=0;i<26;i++){float an=hash2(i,rt/3)*2*PI,r0=.62f+.25f*hash2(i+50,rt/3),ca_=cosf(an),sa=sinf(an);u32 c=k->burn?0xffc8f4ff:0xfffff0c0;
      for(float r=r0;r<1.35f;r+=2.f/v.w){int X=v.w/2+ca_*r*v.w/2,Y=v.h/2+sa*r*v.h/2;if(X>=0&&Y>=0&&X<v.w&&Y<v.h){u32*d=&fb[(v.y+Y)*W+v.x+X];*d=mix(*d,c,(int)(k->zoom*(r-r0)*230)&255);}}}
  if(!k->fin){itembox(v.x+v.w/2-17,v.y+5,k);int bw=big?90:56,bx=v.x+v.w/2-bw/2,by=v.y+v.h-(big?13:9),bh=big?7:4;
    rect_a(bx-1,by-1,bw+2,bh+2,0xff0e1730,220);rect(bx,by,bw*k->turbo/100,bh,k->burn?0xffe8fbff:k->turbo>=100&&(rt/8)&1?0xffffffff:k->turbo>12?0xff40c8ff:0xff6a7890);
    if(big)textc(v.x+v.w/2,by-10,1,k->turbo>=100?0xffffe08a:0xffb8dcf4,k->turbo>=100?"TURBO KLAR!":"TURBO");}
  int mx=v.x+v.w/2,my=v.y+v.h/2-(big?20:8),z=big?6:3;
  if(rt<0&&rt>=-180){snprintf(b,40,"%d",(-rt+59)/60);textc(mx,my-20,z,0xffffd23e,b);}else if(rt>=0&&rt<60)textc(mx,my-20,z,0xff7cf08c,"KJØR!");
  else if(k->fin){if(nk>1){snprintf(b,40,"%d. PLASS",k->rank);textc(mx,v.y+20,big?4:2,rc[k->rank-1],b);}else textc(mx,v.y+20,3,0xffffd23e,"I MÅL!");}
  else if(k->wrong>50&&(rt/15)&1)textc(mx,my,big?3:2,0xffff5040,"FEIL VEI!");
  else if(k->lapt<100&&L>1){textc(mx,my-10,big?3:2,0xffffffff,L==laps?"SISTE RUNDE!":"NY RUNDE");}}
static void draw_race(void){int n=auto_all?1:players;View v[4];if(n==1)v[0]=(View){0,0,W,H};else if(n==2){v[0]=(View){0,0,W,119};v[1]=(View){0,121,W,119};rect(0,119,W,2,0xff10141f);}
  else{for(int i=0;i<4;i++)v[i]=(View){(i&1)*201,(i>>1)*121,199,119};rect(0,0,W,H,0xff10141f);}
  for(int i=0;i<n;i++){draw_world(v[i],cam[i],i);if(!auto_all)hud(v[i],i);}
  if(!auto_all){if(n==1)minimap(W-70,H-70);else if(n==2)minimap(W-68,H/2-32);else if(n==3)minimap(268,150);}}

// ---------- menyer ----------
enum{ST_TITLE,ST_CHAR,ST_TRACK,ST_RACE,ST_PAUSE,ST_RESULT,ST_CUPEND,ST_HELP};
static int st=ST_TITLE,sel,psel,endt,quit,tick,newrec;
static SDL_Window*win;static SDL_Renderer*ren;static SDL_Texture*tex;
static void present(void){SDL_UpdateTexture(tex,NULL,fb,W*4);SDL_RenderClear(ren);SDL_RenderCopy(ren,tex,NULL,NULL);SDL_RenderPresent(ren);}
static void prog(int a,int b){rect(0,0,W,H,0xff14203a);textc(W/2,90,4,0xffffd23e,"FJORDRALLY");textc(W/2,132,1,0xffc8d8ea,"VARMER OPP MOTORENE...");rect(100,150,200,8,0xff26365a);rect(100,150,200*a/b,8,0xffe8483c);if(ren)present();SDL_PumpEvents();}
static void demo(void){auto_all=1;int m=mode;mode=MODE_SINGLE;int sv[4];memcpy(sv,pch,sizeof sv);race_init(rnd()%4,1,8);memcpy(pch,sv,sizeof sv);mode=m;rt=0;for(int i=0;i<nk;i++)K[i].aiw=200;cam_follow(0,1);play_song(0);}
static void start_race(void){auto_all=0;race_init(trk,players,mode==MODE_TIME?1:8);for(int i=0;i<players;i++)cam_follow(i,1);play_song(T->song);st=ST_RACE;endt=0;newrec=0;}
static void to_title(void){st=ST_TITLE;sel=0;demo();}
static void finish_race(void){st=ST_RESULT;sel=0;static const int P[8]={10,8,6,5,4,3,2,1};
  for(int i=0;i<nk;i++){gained[i]=P[K[i].rank-1];if(mode==MODE_CUP)pts[i]+=gained[i];}
  for(int i=0;i<players;i++){if(!K[i].fin)continue;if(!besttime[trk]||K[i].fin<besttime[trk]){besttime[trk]=K[i].fin;newrec=1;}if(!bestlap[trk]||K[i].best<bestlap[trk])bestlap[trk]=K[i].best;}save();play_song(0);}
static const char*mnames[3]={"CUP","ENKELTLØP","TIDSKJØRING"},*dnames[3]={"ROLIG","FRISK","VILL"};
static int moved(int e,int*s,int n){int o=*s;if(e&B_UP)*s=(*s+n-1)%n;if(e&B_DOWN)*s=(*s+1)%n;if(o!=*s)sfx(S_MOVE,1);return o!=*s;}
// motorlyd med fire gir; lette figurer har lysere motor
static void engines(void){if(!adev)return;SDL_LockAudioDevice(adev);music_gain=st==ST_PAUSE?.35f:st==ST_RACE?.85f:1;
  for(int i=0;i<4;i++){Kart*k=&K[i];Engine*e=&eng[i];int on=st==ST_RACE&&i<players&&!k->resp;float vol=.21f/sqrtf(players);e->v=e->skid=e->rough=0;if(!on)continue;
    float g=fabsf(k->s)/VMAX,rev=ctl[i].now&B_GAS?1:0;if(rt<0)g=rev*(.2f+.03f*(rt&3));float q=g*3.7f;int gear=q>3?3:(int)q;
    e->f=(44+gear*8+(q-gear)*34+(k->boost?14:0))*(1+(chars[k->ch].acc-.0155f)*36);e->load=clampf(.25f+rev*.4f+g*.25f+(k->boost?.3f:0),0,1);e->v=vol*(.55f+.45f*e->load);
    e->pan=players>1?(players==2?(i?.35f:-.35f):(i&1?.45f:-.45f)):0;int sf=surf(k->x,k->y);
    if(k->drift&&k->hop<4&&sf!=M_ICE)e->skid=vol*1.15f;if(k->spin)e->skid=vol*1.4f;if(!k->ski&&g>.12f&&(sf==M_OUT||sf==M_ROUGH||sf==M_SHORE))e->rough=1.7f*vol*clampf(g*1.6f,0,1);}
  SDL_UnlockAudioDevice(adev);}
static void update(void){tick++;int e=ctl[0].edge;for(int i=1;i<4;i++)if(st!=ST_CHAR)e|=ctl[i].edge;int hold=0;
  for(int i=0;i<4;i++)if((ctl[i].now&B_START)&&(ctl[i].now&B_SEL))hold=1;if(hold){quit=1;return;} // RetroPie-vane: Start+Select avslutter
  switch(st){
  case ST_TITLE:race_step();cam_follow(0,0);if(rt>3600)demo();moved(e,&sel,6);
    {int d=(e&B_RIGHT?1:0)-(e&B_LEFT?1:0);if(d&&sel>0&&sel<4){if(sel==1)players=(players-1+d+4)%4+1;if(sel==2)diff=(diff+d+3)%3;if(sel==3)music_on=!music_on;sfx(S_MOVE,1);}
     if(d&&sel==0){mode=(mode+d+3)%3;sfx(S_MOVE,1);}
     if(e&B_OK){sfx(S_OK,1);if(sel==0){if(mode==MODE_TIME)players=1;st=ST_CHAR;memset(pready,0,sizeof pready);}else if(sel==1)players=players%4+1;else if(sel==2)diff=(diff+1)%3;else if(sel==3)music_on=!music_on;else if(sel==4)st=ST_HELP;else quit=1;}}break;
  case ST_HELP:if(e){st=ST_TITLE;sfx(S_OK,1);}break;
  case ST_CHAR:{int all=1;for(int p=0;p<players;p++){int q=ctl[p].edge;if(pready[p]){if(q&B_BACK){pready[p]=0;continue;}continue;}all=0;
      int c=pch[p];if(q&B_LEFT)c=(c&4)|((c+3)&3);if(q&B_RIGHT)c=((c&4)|((c+1)&3));if(q&(B_UP|B_DOWN))c^=4;if(c!=pch[p]){pch[p]=c;sfx(S_MOVE,1);}
      if(q&B_OK){int t=0;for(int o=0;o<players;o++)if(o!=p&&pready[o]&&pch[o]==c)t=1;if(t)sfx(S_BUMP,1);else{pready[p]=1;sfx(S_OK,1);}}else if(q&B_BACK){st=ST_TITLE;sfx(S_BACK,1);}}
    if(all&&st==ST_CHAR){if(mode==MODE_CUP){cuprace=0;trk=0;memset(pts,0,sizeof pts);start_race();}else{st=ST_TRACK;auto_all=1;track_load(trk);nk=0;memset(shots,0,sizeof shots);memset(parts,0,sizeof parts);}}break;}
  case ST_TRACK:{int o=trk;if(e&(B_LEFT|B_UP))trk=(trk+3)&3;if(e&(B_RIGHT|B_DOWN))trk=(trk+1)&3;if(trk!=o){sfx(S_MOVE,1);track_load(trk);}rt++;
    if(e&B_OK){sfx(S_OK,1);start_race();}else if(e&B_BACK){demo();st=ST_CHAR;memset(pready,0,sizeof pready);}break;}
  case ST_RACE:race_step();for(int i=0;i<players;i++)cam_follow(i,0);{int all=1;for(int i=0;i<players;i++)if(!K[i].fin)all=0;if(all&&++endt>240)finish_race();}
    if(e&B_START){st=ST_PAUSE;psel=0;sfx(S_MOVE,1);}break;
  case ST_PAUSE:moved(e,&psel,3);if(e&B_OK){sfx(S_OK,1);if(psel==0)st=ST_RACE;else if(psel==1)start_race();else to_title();}else if(e&B_BACK)st=ST_RACE;break;
  case ST_RESULT:if(e&B_OK){sfx(S_OK,1);if(mode==MODE_CUP){if(++cuprace<4){trk=cuprace;start_race();}else{st=ST_CUPEND;sfx(S_WIN,1);}}else{st=ST_TRACK;auto_all=1;nk=0;memset(shots,0,sizeof shots);}}else if(e&B_BACK&&mode!=MODE_CUP)to_title();break;
  case ST_CUPEND:if(e&B_OK)to_title();break;}
#if SDL_VERSION_ATLEAST(2,0,9)
  if(st==ST_RACE&&tick%6==0)for(int i=0;i<players&&i<npads;i++){int hi=K[i].shk?45000:K[i].boost>1?20000:K[i].burn?14000:0;if(hi)SDL_JoystickRumble(pads[i].j,hi,hi/2,130);}
#endif
  engines();}
static void panel(int x,int y,int w,int h){rect_a(x,y,w,h,0xff0e1730,205);frame(x,y,w,h,0xffe8a030);}
static void backdrop(void){for(int y=0;y<H;y++)for(int x=0;x<W;x++)fb[y*W+x]=((x+y+tick/3)>>4)&1?0xff1b2b4e:0xff1f3158;}
static void draw(void){char b[80];
  switch(st){
  case ST_TITLE:{draw_race();static const u32 lc[10]={0xffffd23e,0xffff9a3e,0xffe8483c,0xffffd23e,0xffff9a3e,0xffe8483c,0xffffd23e,0xffff9a3e,0xffe8483c,0xffffd23e};const char*s="FJORDRALLY";
    for(int i=0;i<10;i++){char c[2]={s[i],0};text(W/2-149+i*30,20+3*sinf(tick*.06f+i*.6f),5,lc[i],c);}
    panel(105,84,190,122);const char*l[6];char q[6][40];snprintf(q[0],40,"KJØR: < %s >",mnames[mode]);snprintf(q[1],40,"SPILLERE: < %d >",mode==MODE_TIME?1:players);snprintf(q[2],40,"MOTSTAND: < %s >",dnames[diff]);snprintf(q[3],40,"MUSIKK: < %s >",music_on?"PÅ":"AV");strcpy(q[4],"SLIK SPILLER DU");strcpy(q[5],"AVSLUTT");
    for(int i=0;i<6;i++){l[i]=q[i];if(i==sel)rect_a(109,91+i*18,182,15,0xffe8483c,200);textc(W/2,95+i*18,1,i==sel?0xffffffff:0xffc8d4e8,l[i]);}
    snprintf(b,80,npads?"%d KONTROLLER%s TILKOBLET":"TASTATUR: PILER, X, C, SPACE, ENTER",npads,npads>1?"E":"");textc(W/2,222,1,0xfff0f4fa,b);break;}
  case ST_HELP:{backdrop();panel(20,14,360,212);textc(W/2,24,2,0xffffd23e,"SLIK SPILLER DU");
    static const char*h[]={"NEDERSTE KNAPP (A/B)","GASS","VENSTRE KNAPP (X/Y)","BREMS / RYGG","HØYRE KNAPP (B/A)","BRUK GJENSTAND","HØYRE SKULDER (RB)","HOPP OG SLADD","VENSTRE SKULDER (LB)","TURBO - HOLD INNE","START","PAUSE","START + SELECT","AVSLUTT SPILLET"};
    for(int i=0;i<7;i++){text(34,44+i*10,1,0xff9fd0ff,h[i*2]);text(220,44+i*10,1,0xffffffff,h[i*2+1]);}
    text(34,117,1,0xffffe08a,"SLADD TIL BLÅ ELLER ORANSJE GNISTER, OG SLIPP.");text(34,128,1,0xffffe08a,"SLADD OG MULTER FYLLER TURBOEN.");
    
    for(int i=1;i<I_N;i++){int q=i-1,X=q<5?59+q*70:94+(q-5)*70,Y=q<5?138:174;View v={X-30,Y,60,26};blit(&v,&isp[i],30,23,.55f,0,0,0);textc(X,Y+27,1,0xffffffff,inames[i]);}
    textc(W/2,214,1,0xffb8c8e0,"VAFFEL FYLLER TURBOEN - SKI TÅLER GRESS OG IS");break;}
  case ST_CHAR:{backdrop();textc(W/2,8,2,0xffffd23e,"VELG SJÅFØR");static const u32 pc[4]={0xffe8483c,0xff48a8ff,0xff60d060,0xffffd23e};
    for(int i=0;i<8;i++){int x=8+(i&3)*97,y=28+(i>>2)*86;rect_a(x,y,93,82,0xff0e1730,190);int hot=0;
      for(int p=0;p<players;p++)if(pch[p]==i){int o=hot*2;frame(x+o,y+o,93-2*o,82-2*o,pc[p]);frame(x+1+o,y+1+o,91-2*o,80-2*o,pc[p]);snprintf(b,80,pready[p]?"P%d OK":"P%d",p+1);text(x+5,y+5+hot*9,1,pc[p],b);hot++;}
      View v={x+2,y+2,89,78};int fr=hot?(tick/6)%24:10;blit(&v,&kart[i][fr>12?24-fr:fr],44,62,.72f,fr>12,0,0);textc(x+46,y+70,1,0xffffffff,chars[i].name);}
    const Char*c=&chars[pch[0]];snprintf(b,80,"%s ER EN %s",c->name,c->kind);textc(W/2,203,1,0xffc8d8ea,b);
    const char*n[3]={"TOPPFART","AKSELERASJON","STYRING"};float vv[3]={(c->spd-.97f)/.07f,(c->acc-.012f)/.0085f,(c->hnd-.88f)/.22f};
    for(int i=0;i<3;i++){int x=14+i*130;text(x,216,1,0xffb8c8e0,n[i]);rect(x,226,110,5,0xff0e1730);rect(x,226,110*clampf(vv[i],.05f,1),5,0xffe8a030);}break;}
  case ST_TRACK:{Cam c;int i=wrapi(rt/2);c.x=cx[i];c.y=cy[i];c.a=ca[wrapi(i+8)];draw_world((View){0,0,W,H},c,-1);rect_a(0,0,W,46,0xff0e1730,190);textc(W/2,8,2,0xffffd23e,T->name);textc(W/2,30,1,0xffc8d8ea,T->desc);
    panel(W-78,H-90,72,72);for(int j=0;j<64;j++)for(int q=0;q<64;q++)if(mini[j*64+q])fb[(H-86+j)*W+W-74+q]=mini[j*64+q];
    panel(8,H-50,180,42);snprintf(b,80,"BESTE TID   %s",tstr(besttime[trk]));text(16,H-42,1,0xffffffff,b);snprintf(b,80,"BESTE RUNDE %s",tstr(bestlap[trk]));text(16,H-30,1,0xffffffff,b);text(16,H-18,1,0xffffe08a,"< VELG BANE >");break;}
  case ST_RACE:draw_race();break;
  case ST_PAUSE:draw_race();rect_a(0,0,W,H,0xff0a1020,110);panel(110,70,180,100);textc(W/2,82,2,0xffffd23e,"PAUSE");{const char*l[3]={"FORTSETT","START PÅ NYTT","HOVEDMENY"};for(int i=0;i<3;i++){if(i==psel)rect_a(114,107+i*19,172,15,0xffe8483c,200);textc(W/2,111+i*19,1,0xffffffff,l[i]);}}break;
  case ST_RESULT:case ST_CUPEND:{backdrop();int ce=st==ST_CUPEND;panel(40,8,320,224);textc(W/2,16,2,0xffffd23e,ce?"CUPEN ER AVGJORT!":T->name);
    int o[NK];for(int i=0;i<nk;i++)o[i]=i;for(int i=0;i<nk;i++)for(int j=i+1;j<nk;j++)if(ce?(pts[o[j]]>pts[o[i]]||(pts[o[j]]==pts[o[i]]&&K[o[j]].rank<K[o[i]].rank)):K[o[j]].rank<K[o[i]].rank){int t=o[i];o[i]=o[j];o[j]=t;}
    if(nk==1){textc(W/2,60,3,0xffffffff,tstr(K[0].fin));snprintf(b,80,"BESTE RUNDE %s",tstr(K[0].best));textc(W/2,96,1,0xffc8d8ea,b);snprintf(b,80,"REKORD %s",tstr(besttime[trk]));textc(W/2,112,1,0xffc8d8ea,b);}
    else for(int i=0;i<nk;i++){Kart*k=&K[o[i]];int y=38+i*21;if(k->human)rect_a(44,y-1,312,20,0xffe8483c,150);snprintf(b,80,"%d.",i+1);text(52,y+6,1,i?0xffffffff:0xffffd23e,b);View v={70,y-3,30,24};blit(&v,&kart[k->ch][11],15,20,.24f,0,0,0);
      text(108,y+6,1,0xffffffff,chars[k->ch].name);if(!ce)text(180,y+6,1,0xffc8d8ea,k->fin?tstr(k->fin):"");if(mode==MODE_CUP){if(!ce){snprintf(b,80,"+%d",gained[o[i]]);text(250,y+6,1,0xff7cf08c,b);}snprintf(b,80,"%d P",pts[o[i]]);text(300,y+6,1,0xffffe08a,b);}}
    if(newrec&&!ce&&(tick/20)&1)textc(W/2,nk==1?140:210,nk==1?2:1,0xff7cf08c,"NY BANEREKORD!");textc(W/2,221,1,0xffb8c8e0,"TRYKK GASS FOR Å FORTSETTE");break;}}}
static void shot(const char*n){SDL_Surface*s=SDL_CreateRGBSurfaceWithFormatFrom(fb,W,H,32,W*4,SDL_PIXELFORMAT_ARGB8888);SDL_SaveBMP(s,n);SDL_FreeSurface(s);}
static int selftest(const char*dir){char p[600];int bad=0;sprites_init(prog);
  for(int t=0;t<4;t++){trk=t;mode=MODE_SINGLE;players=1;auto_all=1;race_init(t,1,8);cam_follow(0,1);float mc=0;for(int i=0;i<N;i++)if(fabsf(curv[i])>mc)mc=fabsf(curv[i]);
    int resp=0,items=0;Uint64 q=0;int fr=0;auto_all=1;
    for(int f=0;f<60*200;f++){int r0[NK],i0[NK];for(int i=0;i<nk;i++){r0[i]=K[i].resp;i0[i]=K[i].item;}race_step();cam_follow(0,0);
      for(int i=0;i<nk;i++){if(!r0[i]&&K[i].resp)resp++;if(i0[i]&&!K[i].item)items++;}
      if(f%300==0){Uint64 a=SDL_GetPerformanceCounter();draw_race();q+=SDL_GetPerformanceCounter()-a;fr++;}
      if(f==240||f==700||f==1500){auto_all=0;draw_race();auto_all=1;snprintf(p,600,"%s/t%d_%d.bmp",dir,t,f);shot(p);}
      int all=1;for(int i=0;i<nk;i++)if(!K[i].fin)all=0;if(all)break;}
    printf("%s: N=%d minradius=%.0f vann/ute=%d gjenstander=%d tegn=%.2fms tider:",T->name,N,96/mc,resp,items,q*1000./SDL_GetPerformanceFrequency()/fr);
    for(int i=0;i<nk;i++){printf(" %s",tstr(K[i].fin));if(!K[i].fin)bad=1;}puts("");
    SDL_Surface*s=SDL_CreateRGBSurfaceWithFormat(0,512,512,32,SDL_PIXELFORMAT_ARGB8888);for(int y=0;y<512;y++)for(int x=0;x<512;x++)((u32*)s->pixels)[y*512+x]=pal[map[y*4*MS+x*4]];
    snprintf(p,600,"%s/map%d.bmp",dir,t);SDL_SaveBMP(s,p);SDL_FreeSurface(s);}
  trk=0;players=1;start_race();rt=0;K[0].turbo=100;K[0].aiw=99999;for(int f=0;f<45;f++){auto_all=1;race_step();auto_all=0;K[0].burn=1;K[0].zoom=1;K[0].item=I_SNOW3;K[0].cnt=3;K[0].roll=0;cam_follow(0,0);}draw_race();snprintf(p,600,"%s/turbo.bmp",dir);shot(p);
  for(int t=1;t<I_N;t++){K[0].item=t;K[0].cnt=1;K[0].roll=K[0].spin=0;use_item(0);if(K[0].item)bad=1;}
  auto_all=0;for(players=2;players<5;players++){trk=players-1;start_race();auto_all=1;for(int f=0;f<600;f++){race_step();for(int i=0;i<players;i++)cam_follow(i,0);}auto_all=0;draw_race();snprintf(p,600,"%s/split%d.bmp",dir,players);shot(p);}
  players=1;to_title();for(int i=0;i<300;i++)race_step(),cam_follow(0,0);
  for(st=ST_TITLE;st<=ST_HELP;st++){if(st==ST_RACE)continue;if(st==ST_RESULT){mode=MODE_CUP;auto_all=0;}if(st==ST_CHAR)players=3;else players=1;draw();snprintf(p,600,"%s/menu%d.bmp",dir,st);shot(p);}
  return bad;}
static int bench,frames;static Uint32 b0;static Uint64 fq,last;static double acc;
static void frame_step(void){SDL_Event e;while(SDL_PollEvent(&e)){if(e.type==SDL_QUIT)quit=1;if(e.type==SDL_JOYDEVICEADDED||e.type==SDL_JOYDEVICEREMOVED){pads_scan();}}
  Uint64 n=SDL_GetPerformanceCounter();acc+=(double)(n-last)/fq*60;last=n;if(acc>6)acc=6;
  if(acc<1){
#ifndef __EMSCRIPTEN__
    SDL_Delay(1);
#endif
    return;}
  while(acc>=1){input_poll(players);int s0=st;update();acc-=1;if(st!=s0){for(int i=0;i<4;i++)ctl[i].edge=0;}}
#ifdef __EMSCRIPTEN__
  if(quit){quit=0;if(st!=ST_TITLE)to_title();} // ingenting aa avslutte til i nettleseren
#endif
  draw();present();frames++;
  if(bench&&SDL_GetTicks()-b0>8000){fprintf(stderr,"fps: %.1f\n",frames*1000./(SDL_GetTicks()-b0));quit=1;}}
int main(int c,char**v){setvbuf(stdout,NULL,_IOLBF,0);
  if(c>2&&!strcmp(v[1],"--test"))return selftest(v[2]);
  if(c>2&&!strcmp(v[1],"--lyd"))return audiotest(v[2]);
  int windowed=c>1&&!strcmp(v[1],"--window");bench=c>1&&!strcmp(v[1],"--bench");
#ifdef __EMSCRIPTEN__
  windowed=1;
#endif
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"nearest");SDL_SetHint("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS","1");
  if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_JOYSTICK|SDL_INIT_GAMECONTROLLER)){fprintf(stderr,"SDL: %s\n",SDL_GetError());return 1;}
  if(SDL_InitSubSystem(SDL_INIT_AUDIO))fprintf(stderr,"lyd: %s\n",SDL_GetError());
  win=SDL_CreateWindow("Fjordrally",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,W*3,H*3,windowed?SDL_WINDOW_RESIZABLE:SDL_WINDOW_FULLSCREEN_DESKTOP);
  if(!win){fprintf(stderr,"vindu: %s\n",SDL_GetError());return 1;}
  ren=SDL_CreateRenderer(win,-1,SDL_RENDERER_ACCELERATED|SDL_RENDERER_PRESENTVSYNC);if(!ren)ren=SDL_CreateRenderer(win,-1,0);
  if(!ren){fprintf(stderr,"tegner: %s\n",SDL_GetError());return 1;}
  SDL_RendererInfo ri;SDL_GetRendererInfo(ren,&ri);int ow,oh;SDL_GetRendererOutputSize(ren,&ow,&oh);fprintf(stderr,"bilde: %s/%s %dx%d\n",SDL_GetCurrentVideoDriver(),ri.name,ow,oh);
  SDL_RenderSetLogicalSize(ren,W,H);SDL_ShowCursor(0);tex=SDL_CreateTexture(ren,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,W,H);
  load_save();audio_init();Uint32 t0=SDL_GetTicks();rs=(t0^(u32)SDL_GetPerformanceCounter())|1;prog(0,1);sprites_init(prog);pads_scan();to_title();
  fprintf(stderr,"lastet paa %u ms, lyd: %s\n",SDL_GetTicks()-t0,adev?SDL_GetCurrentAudioDriver():"ingen");
  fq=SDL_GetPerformanceFrequency();last=SDL_GetPerformanceCounter();b0=SDL_GetTicks();
#ifdef __EMSCRIPTEN__
  emscripten_set_main_loop(frame_step,0,1);
#endif
  while(!quit)frame_step();
  if(adev)SDL_CloseAudioDevice(adev);SDL_Quit();return 0;}
