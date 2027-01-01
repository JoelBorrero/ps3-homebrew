// Fjordrally - lyd: alt syntetiseres i sanntid, egenkomponert musikk
#pragma once
#include "gfx.h"
#define RATE 44100
// ---------- musikk ----------
// mel: 8 takter a 8 aattendedeler. a,b,c.. = trinn i skalaen, '.' = hold, '-' = pause. ch: en akkord (trinn) per takt.
// Formen er A A B A; andre A faar en andrestemme. trommer: k=basstromme s=skarp h=hi-hat o=basstromme+hi-hat x=skarp+hi-hat
enum{L_SOFT,L_FIDDLE,L_BELL,L_ACCORDION,L_SYNTH};
typedef struct{float bpm,swing;int root;int scale[7];int lead;float pad;const char*mel[2],*ch[2],*drum[2];}Song;
static const Song songs[5]={
 {104,.12f,53,{0,2,4,5,7,9,11},L_SOFT,.9f,{"e.h.j.h.j...h.f.f.h.k.h.i...g.e.e.h.j.l.j.h.f.h.k.j.h.f.g.i.i---","h..jh.f.g..e..c.f..hf.d.e...c...h..kj.l.l..jg.e.f.h.k.h.i.g.i---"},{"afdeafde","fcdafcde"},{"k.h.s.h.","k.hks.hh"}},
 {150,0,57,{0,2,4,6,7,9,11},L_FIDDLE,0,{"a.ceheceb.dfidfia.cehjheg.e.b.e.a.ceheceb.dfifkfl.i.g.e.h...h---","j..hf.h.g..ec.e.f..db.d.e...h...j..hj.l.l..jg.j.k.i.f.d.b.e.g.i."},{"abaeabea","fcbafcbe"},{"o.h.x.hk","o.hkx.hh"}},
 {136,0,57,{0,2,3,5,7,8,10},L_BELL,1,{"h...e...f..hj...g..jl...k...i...h..ej..hk..hf...i.g.e.g.h.....--","f.h.k.h.e.h.j.h.f.h.k.m.l...j...j.h.f.h.g.e.c.e.b.e.g.i.h...h---"},{"afcgadea","dadafcea"},{"k..hs..h","k.hks.kh"}},
 {126,.3f,60,{0,2,4,5,7,9,10},L_ACCORDION,0,{"a.a.c.e.e..fe.c.d.d.b.d.f...d.f.h.h.e.c.g..fd.b.d.f.h.f.e...a---","h..hf.f.e..ec.c.d.f.g.i.h...e...k..kh.h.j..je.e.g.d.b.g.a...a---"},{"aagdagda","dagadaga"},{"k.hhs.hh","k.hks.hh"}},
 {132,0,54,{0,2,3,5,7,8,10},L_SYNTH,1,{"e...h...f...h.j.i...k.i.g..ie...h...l...j..hf...i.k.i.g.h.....--","c.f.h.j.d.g.i.k.l...j.h.e...e...h.j.m.j.k.i.g.i.g.i.l.i.h...h---"},{"afgeafga","fgaafgea"},{"o.h.x.h.","o.hox.hh"}}};
static float hz(float n){return 440*powf(2,(n-69)/12);}
static int deg(const Song*s,int d){int o=d>=0?d/7:-((6-d)/7);return s->root+s->scale[d-7*o]+12*o;}
static float frac(float p){return p-floorf(p);}
static float blep(float t,float dt){if(t<dt){t/=dt;return t+t-t*t-1;}if(t>1-dt){t=(t-1)/dt;return t*t+t+t+1;}return 0;}
static float saw(float*ph,float f){float dt=f/RATE;*ph=frac(*ph+dt);return 2**ph-1-blep(*ph,dt);}
static float pulse(float*ph,float f,float w){float dt=f/RATE;*ph=frac(*ph+dt);return (*ph<w?1:-1)+blep(*ph,dt)-blep(frac(*ph+1-w),dt)+1-2*w;}
static float tri(float*ph,float f){*ph=frac(*ph+f/RATE);return 4*fabsf(*ph-.5f)-1;}
static float sine(float*ph,float f){*ph=frac(*ph+f/RATE);float x=*ph*2-1;return -4*x*(1-fabsf(x));} // rask tilnaerming
static u32 anz=77;static float noise1(void){anz=anz*1664525+1013904223;return (int)(anz>>8&0xffff)/32768.f-1;}
static int song=-1,music_on=1;static float music_rate=1,music_gain=1;static double mpos;static int mreset=1;
#define ECHO 65536
static float echo_l[ECHO],echo_r[ECHO];static int epos;
static void music(float*L,float*R){
  static int step=-1,t0,tb,held,ta,rel;static float lf,lt,hf,ph[16],lp1,lp2,hlp,blp,bassf,arpf,padf[3],padlp,gain;static char dr;static float dph;
  if(mreset){mreset=0;step=-1;held=0;rel=1;t0=tb=ta=1<<20;lf=lt=hf=0;dr=0;padf[0]=0;memset(echo_l,0,sizeof echo_l);memset(echo_r,0,sizeof echo_r);}
  if(song<0||!music_on)return;
  const Song*s=&songs[song];mpos+=s->bpm*music_rate*2/60/RATE;if(mpos>=256)mpos-=256;
  float pair=fmodf((float)mpos,2),sw=1+s->swing;int st=((int)mpos/2)*2+(pair>=sw);
  if(st!=step){step=st;int sec=st/64,B=sec==2,i=st%64,bar=i/8,c=s->ch[B][bar]-'a';char m=s->mel[B][i];
    if(m=='-')rel=1;else if(m!='.'){int d=m-'a';lt=hz(deg(s,d)+12);if(!lf||rel)lf=lt;t0=0;rel=0;
      // andrestemme: naermeste akkordtone under melodien
      int h=d-2;while(((h-c)%7+7)%7!=0&&((h-c)%7+7)%7!=2&&((h-c)%7+7)%7!=4)h--;held=sec==1||sec==3;hf=held?hz(deg(s,h)+12):0;}
    static const int arp[8]={0,2,4,7,4,2,4,2};arpf=hz(deg(s,c+arp[i%8]));ta=0;
    static const int bs[8]={0,-99,0,-99,4,-99,0,2};int q=bs[i%8];if(s->lead==L_SYNTH)q=i%2?7:0;if(q>-99){bassf=hz(deg(s,c+q)-24);tb=0;}
    if(i%8==0)for(int k=0;k<3;k++)padf[k]=hz(deg(s,c+k*2));
    dr=s->drum[bar==7||bar==3][i%8];dph=0;}
  int tn=t0;t0++;ta++;tb++;static int td;static int ls=-1;if(ls!=step){ls=step;td=0;}td++;
  float sec=(float)tn/RATE,l=0,r=0;lf+=(lt-lf)*(s->lead==L_FIDDLE?.004f:.02f);
  gain+=((rel?0:1)-gain)*(rel?.0006f:.004f);
  // melodi
  if(lf>0&&gain>.001f){float vib=1+.0045f*sinf(sec*34)*clampf(sec*3-.4f,0,1),f=lf*vib,x=0,w=0,cut;
    switch(s->lead){
    case L_SOFT:x=.5f*tri(ph,f)+.22f*pulse(ph+1,f*1.003f,.5f);w=x;cut=.2f+.3f*expf(-sec*5);x*=.6f+.5f*expf(-sec*4);w=x;break;
    case L_FIDDLE:x=.34f*saw(ph,f)+.2f*saw(ph+1,f*1.004f);w=.34f*saw(ph+2,f*.997f)+.2f*x;cut=.32f+.2f*expf(-sec*9);{float dn=.05f*saw(ph+3,hz(s->root));x+=dn;w+=dn;}break;
    case L_BELL:{float md=sine(ph,f*3.01f)*.13f*expf(-sec*6);ph[1]=frac(ph[1]+f/RATE);x=sinf(2*PI*(ph[1]+md))*expf(-sec*2.2f)*.62f+.12f*sine(ph+2,f*2)*expf(-sec*4);w=x;cut=.7f;break;}
    case L_ACCORDION:x=.2f*pulse(ph,f*1.005f,.32f)+.14f*pulse(ph+1,f*.5f,.4f);w=.2f*pulse(ph+2,f*.995f,.32f)+.14f*pulse(ph+3,f*.5f,.4f);cut=.38f;break;
    default:x=.2f*saw(ph,f*1.006f)+.17f*saw(ph+1,f);w=.2f*saw(ph+2,f*.994f)+.17f*saw(ph+3,f*.5f);cut=.22f+.4f*expf(-sec*6);}
    lp1+=(x-lp1)*cut;lp2+=(w-lp2)*cut;l+=lp1*gain*.62f;r+=lp2*gain*.62f;
    if(hf>0){float h=.18f*tri(ph+4,hf)+.06f*pulse(ph+5,hf,.5f);hlp+=(h-hlp)*.2f;l+=hlp*gain*.5f;r+=hlp*gain*.9f;}}
  // plukket akkompagnement, veksler side
  {float e=expf(-(float)ta/RATE*11)*clampf(ta/60.f,0,1),a=(.5f*tri(ph+6,arpf)+.12f*pulse(ph+7,arpf,.25f))*e*.24f;float p=step&1?.75f:.3f;l+=a*(1-p)*1.4f;r+=a*p*1.4f;}
  if(s->pad>0&&padf[0]>0){float a=0,b=0;for(int k=0;k<3;k++){a+=tri(ph+8+k,padf[k]*1.002f);b+=(k&1?-1:1)*a*.2f;}a*=.045f*s->pad;padlp+=(a-padlp)*.08f;l+=padlp;r+=padlp*.8f+b*.02f;}
  {float e=(.25f+.75f*expf(-(float)tb/RATE*5))*clampf(tb/80.f,0,1),b=.62f*tri(ph+12,bassf)+.3f*saw(ph+13,bassf);blp+=(b-blp)*.07f;l+=blp*e*.42f;r+=blp*e*.42f;}
  // trommer
  float dt=(float)td/RATE,d=0;
  if(dr=='k'||dr=='o'){dph+=(46+130*expf(-dt*38))/RATE;d+=sinf(2*PI*dph)*expf(-dt*13)*.62f;}
  if(dr=='s'||dr=='x'){float n=noise1();static float hp;hp+=(n-hp)*.25f;d+=((n-hp)*.34f+sinf(2*PI*190*dt)*.24f)*expf(-dt*19);}
  l+=d;r+=d;if(dr=='h'||dr=='o'||dr=='x'){float n=noise1();static float hp;hp+=(n-hp)*.6f;float h=(n-hp)*expf(-dt*(step%4==2?28:55))*.16f;l+=h*.7f;r+=h;}
  // ekko, veksler mellom sidene
  int dl=(int)(RATE*60/(s->bpm*music_rate)*.75f)&(ECHO-1),rp=(epos-dl)&(ECHO-1);float el=echo_l[rp],er=echo_r[rp];
  echo_l[epos]=(l-d)*.24f+er*.34f;echo_r[epos]=(r-d)*.16f+el*.34f;epos=(epos+1)&(ECHO-1);l+=el;r+=er;
  static float mg=1;mg+=(music_gain-mg)*.0004f;*L+=l*mg*.62f;*R+=r*mg*.62f;}
// ---------- effekter ----------
// type: 0 firkant 1 trekant 2 smal puls 3 sag 4 sinus 9 stoey rundt frekvensen f
typedef struct{int type;float f,sl,ph,vol,pan;int t,len,att;float b,l;}Voice;
static Voice vox[24];static SDL_AudioDeviceID adev;static int offline;
typedef struct{float f,v,skid,rough,load,pan, cf,cv,cs,cr,cl,ph,ph2,lp,lp2,nb,nl,nr;}Engine; // de foerste settes av spillet, resten er tilstand
static Engine eng[4];
static void mix_audio(int16_t*o,int n){
  float coef[24];for(int k=0;k<24;k++)coef[k]=0;
  for(int i=0;i<n;i++){float l=0,r=0;music(&l,&r);
    for(int k=0;k<4;k++){Engine*e=&eng[k];e->cv+=(e->v-e->cv)*.0007f;e->cs+=(e->skid-e->cs)*.0015f;e->cr+=(e->rough-e->cr)*.001f;if(e->cv<.0005f&&e->cs<.0005f)continue;
      e->cf+=(e->f-e->cf)*.0012f;e->cl+=(e->load-e->cl)*.0008f;float f=e->cf*(1+.012f*noise1());
      float x=.7f*saw(&e->ph,f)+.55f*pulse(&e->ph2,f*.5f,.38f);float c=.045f+.10f*e->cl;e->lp+=(x-e->lp)*c;e->lp2+=(e->lp-e->lp2)*(c*1.6f);x=e->lp2*e->cv;
      float ns=noise1();e->nl+=.24f*e->nb;e->nb+=.24f*(ns-e->nl-.22f*e->nb);x+=e->nb*e->cs*.32f;e->nr+=(ns-e->nr)*.03f;x+=e->nr*e->cr*1.1f;
      l+=x*(1-e->pan);r+=x*(1+e->pan);}
    for(int k=0;k<24;k++){Voice*v=&vox[k];if(v->t>=v->len)continue;if(v->t<0){v->t++;continue;}
      float e=1-(float)v->t/v->len,x;e*=e;if(v->t<v->att)e*=(float)v->t/v->att;
      if(v->type==9){if(!(v->t&31)||!coef[k])coef[k]=2*sinf(PI*clampf(v->f,20,7000)/RATE);v->l+=coef[k]*v->b;v->b+=coef[k]*(noise1()-v->l-.55f*v->b);x=v->b*1.5f;}
      else x=v->type==0?.6f*pulse(&v->ph,v->f,.5f):v->type==1?tri(&v->ph,v->f):v->type==2?.6f*pulse(&v->ph,v->f,.25f):v->type==3?.7f*saw(&v->ph,v->f):sine(&v->ph,v->f);
      x*=v->vol*e;l+=x*(1-v->pan);r+=x*(1+v->pan);v->f=clampf(v->f*v->sl,10,12000);v->t++;}
    o[i*2]=(int16_t)(tanhf(l*.95f)*31000);o[i*2+1]=(int16_t)(tanhf(r*.95f)*31000);}}
static void audio_cb(void*u,Uint8*st,int bytes){(void)u;mix_audio((int16_t*)st,bytes/4);}
static void voice(int type,float f0,float f1,float vol,float delay,float att,float sec,float pan){if(!adev&&!offline)return;if(adev)SDL_LockAudioDevice(adev);int b=0;
  for(int k=0;k<24;k++){if(vox[k].t>=vox[k].len){b=k;break;}if(vox[k].len-vox[k].t<vox[b].len-vox[b].t)b=k;}
  int len=sec*RATE;vox[b]=(Voice){type,f0,powf(f1/f0,1.f/len),0,vol,pan,-(int)(delay*RATE),len,(int)(att*RATE)+40,0,0};if(adev)SDL_UnlockAudioDevice(adev);}
static void play_song(int s){if(adev)SDL_LockAudioDevice(adev);music_rate=1;music_gain=1;if(song!=s){song=s;mpos=0;mreset=1;}if(adev)SDL_UnlockAudioDevice(adev);}
enum{S_MOVE,S_OK,S_BEEP,S_GO,S_BOX,S_BOOST,S_HIT,S_THROW,S_BUMP,S_HOP,S_LAP,S_SPLASH,S_SHIELD,S_WIN,S_TICK,S_GOT,S_FINAL,S_WIND,S_BACK,S_LOSE,S_N};
static void notes(int type,const int*m,int n,float gap,float vol,float sec){for(int i=0;i<n;i++){float f=hz(m[i]);voice(type,f,f,vol,i*gap,.003f,i==n-1?sec*2.2f:sec,(i&1?.25f:-.25f));}}
static void sfx(int s,float v){if(v<=.03f)return;switch(s){
  case S_MOVE:voice(1,620,700,.34f*v,0,.002f,.06f,0);break;
  case S_OK:notes(1,(int[]){72,79},2,.06f,.32f*v,.14f);break;
  case S_BACK:notes(1,(int[]){72,65},2,.06f,.26f*v,.12f);break;
  case S_BEEP:voice(0,440,440,.24f*v,0,.003f,.35f,0);voice(4,880,880,.18f*v,0,.003f,.45f,0);break;
  case S_GO:voice(0,880,880,.24f*v,0,.003f,.9f,0);voice(4,1320,1320,.16f*v,0,.003f,1,.2f);voice(3,440,440,.12f*v,0,.003f,.8f,-.2f);break;
  case S_BOX:voice(9,2600,900,.4f*v,0,.001f,.14f,0);notes(1,(int[]){76,81,85,88},4,.045f,.26f*v,.13f);break;
  case S_TICK:voice(2,1150,1100,.22f*v,0,.001f,.03f,0);break;
  case S_GOT:notes(4,(int[]){81,88},2,.07f,.34f*v,.2f);break;
  case S_BOOST:voice(9,350,4200,.75f*v,0,.05f,.75f,0);voice(3,85,300,.26f*v,0,.02f,.6f,0);voice(4,60,38,.5f*v,0,.003f,.3f,0);break;
  case S_HIT:voice(4,190,42,.75f*v,0,.001f,.35f,0);voice(9,2400,300,.7f*v,0,.001f,.4f,0);voice(1,720,210,.28f*v,.05f,.005f,.5f,.2f);break;
  case S_THROW:voice(9,700,2600,.45f*v,0,.02f,.22f,0);voice(1,420,880,.24f*v,0,.004f,.16f,0);break;
  case S_BUMP:voice(4,140,60,.6f*v,0,.001f,.14f,0);voice(9,1100,400,.4f*v,0,.001f,.09f,0);break;
  case S_HOP:voice(4,230,520,.36f*v,0,.004f,.14f,0);break;
  case S_LAP:notes(1,(int[]){74,78,81},3,.09f,.34f*v,.22f);break;
  case S_FINAL:notes(0,(int[]){74,74,81,86},4,.1f,.2f*v,.2f);notes(1,(int[]){62,62,69,74},4,.1f,.3f*v,.25f);break;
  case S_SPLASH:voice(9,1400,350,.95f*v,0,.004f,.8f,0);voice(9,4200,1500,.4f*v,.05f,.03f,.7f,.4f);for(int i=0;i<4;i++)voice(4,260+i*70,620+i*110,.2f*v,.25f+i*.09f,.005f,.1f,i&1?.4f:-.4f);break;
  case S_SHIELD:voice(4,440,660,.28f*v,0,.03f,.6f,-.3f);voice(4,554,831,.24f*v,.04f,.03f,.6f,.3f);voice(1,880,1320,.12f*v,.08f,.03f,.5f,0);break;
  case S_WIND:voice(9,250,1500,1.1f*v,0,.25f,1.1f,-.5f);voice(9,1700,300,.9f*v,.25f,.2f,1.2f,.5f);break;
  case S_WIN:notes(1,(int[]){69,74,78,81,78,86},6,.12f,.38f*v,.3f);notes(2,(int[]){57,62,66,69,66,74},6,.12f,.16f*v,.3f);voice(4,147,147,.3f*v,.6f,.01f,1.1f,0);break;
  case S_LOSE:notes(1,(int[]){69,67,64,62},4,.17f,.36f*v,.3f);notes(2,(int[]){57,55,52,50},4,.17f,.12f*v,.3f);break;}}
static void audio_init(void){SDL_AudioSpec a={0};a.freq=RATE;a.format=AUDIO_S16SYS;a.channels=2;a.samples=1024;a.callback=audio_cb;
  adev=SDL_OpenAudioDevice(NULL,0,&a,NULL,0);if(adev)SDL_PauseAudioDevice(adev,0);else fprintf(stderr,"lyd: %s\n",SDL_GetError());}
// Skriver alle laater og effekter til wav-filer og maaler dem
static int wav(const char*dir,const char*name,float sec){int n=sec*RATE;int16_t*b=malloc(n*4);Uint64 t=SDL_GetPerformanceCounter();for(int i=0;i<n;i+=1024)mix_audio(b+i*2,n-i<1024?n-i:1024);
  double ms=(SDL_GetPerformanceCounter()-t)*1000./SDL_GetPerformanceFrequency();double q=0,dc=0;int pk=0,clip=0;for(int i=0;i<n*2;i++){int a=abs(b[i]);if(a>pk)pk=a;clip+=a>30000;q+=(double)b[i]*b[i];dc+=b[i];}
  char p[600];snprintf(p,600,"%s/%s.wav",dir,name);FILE*f=fopen(p,"wb");if(!f){free(b);return 1;}u32 h[11]={0x46464952,36+n*4,0x45564157,0x20746d66,16,0x20001,RATE,RATE*4,0x100004,0x61746164,n*4};fwrite(h,4,11,f);fwrite(b,4,n,f);fclose(f);free(b);
  float rms=sqrt(q/(n*2))/32768;printf("%-12s topp %.2f rms %.3f metning %.3f%% dc %+.4f cpu %.1f%%\n",name,pk/32768.,rms,clip*100./(n*2),dc/(n*2)/32768,ms/(sec*10));return rms<.001f||clip>n/100;}
static int audiotest(const char*dir){offline=1;int bad=0;char nm[32];
  for(int i=0;i<5;i++){for(int j=0;j<2;j++)if(strlen(songs[i].mel[j])!=64||strlen(songs[i].ch[j])!=8||strlen(songs[i].drum[j])!=8){printf("feil lengde i laat %d\n",i);return 1;}
    play_song(i);snprintf(nm,32,"musikk%d",i);bad|=wav(dir,nm,256*30/songs[i].bpm);}
  // motor: gass gjennom girene, sladd, gress, og slipp
  song=-1;
  for(int d=0;d<3;d++){eng[0]=(Engine){.f=50+d*40,.v=.2f,.load=.4f+d*.3f,.skid=d==1?.24f:0,.rough=d==2?.34f:0};snprintf(nm,32,"motor%d",d);bad|=wav(dir,nm,2);}
  eng[0].v=eng[0].skid=eng[0].rough=0;wav(dir,"motor_slipp",1);
  static const char*sn[S_N]={"flytt","ok","pip","kjor","kasse","boost","treff","kast","dunk","hopp","runde","plask","skjold","seier","tikk","fikk","siste","vind","tilbake","tap"};
  for(int i=0;i<S_N;i++){sfx(i,1);snprintf(nm,32,"fx_%s",sn[i]);bad|=wav(dir,nm,2.2f);}return bad;}
