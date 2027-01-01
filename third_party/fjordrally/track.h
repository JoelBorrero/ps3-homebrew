// Fjordrally - baner: spline -> palettert kart, bakgrunn, pynt
#pragma once
#include "gfx.h"
#define MS 2048
#define MAXN 1600
#define BGW 2048
#define BGH 100
enum{M_OUT,M_ROUGH,M_ROAD,M_CURBA,M_CURBB,M_LINE,M_WATER,M_SHORE,M_ICE,M_BOOST,M_BOOST2,M_CHKA,M_CHKB,M_PLANK,M_N};
enum{O_PINE,O_SNOWPINE,O_BIRCH,O_CABIN,O_ROCK,O_SNOWMAN,O_LAMP,O_BARREL,O_CRYSTAL,O_N};
typedef struct{const char*name,*desc;float hw;int wall,npt;float pt[18][2];u32 mat[M_N];u32 fog,sky0,sky1,mt0,mt1;int night,obj[4],nobj,song;}TrackDef;
static const TrackDef tracks[4]={
 {"FJORDRUNDEN","GRØNNE LIER OG KALDT VANN",92,0,12,{{330,1350},{330,950},{400,520},{760,330},{1130,450},{1260,790},{1530,850},{1730,1120},{1650,1530},{1290,1680},{960,1480},{620,1720}},
  {0xff4f9a45,0xff58a84c,0xff7b7f8a,0xffd8453c,0xfff2efe6,0xffe8e4d0,0xff2f6fae,0xffd9c48a,0xffbfe6f5,0xffffb52e,0xffff7a1e,0xfff4f4f4,0xff22252c,0xffa9794a},
  0xffc4dcea,0xff4a94d8,0xffcfe6f2,0xff5d7f9c,0xff3f7a58,0,{O_PINE,O_BIRCH,O_CABIN,O_ROCK},150,1},
 {"HØYFJELLET","SNØ, IS OG SLEPNE SVINGER",88,0,14,{{1000,1750},{600,1740},{320,1500},{420,1150},{760,1040},{720,720},{380,560},{560,280},{1000,300},{1230,620},{1580,480},{1760,820},{1500,1160},{1640,1560}},
  {0xffdfe9f2,0xffe9f1f8,0xff9aa6b8,0xff2f62b0,0xfff5f8fb,0xff6f7d92,0xff4a86b8,0xffc3d6e6,0xff9fdcf2,0xffffb52e,0xffff7a1e,0xfff4f4f4,0xff22252c,0xffa9794a},
  0xffe3edf5,0xff7fb2dc,0xffeaf2f8,0xff8ea6c0,0xffcfdeeb,0,{O_SNOWPINE,O_SNOWPINE,O_SNOWMAN,O_ROCK},150,2},
 {"BRYGGEKANTEN","SMALE PLANKER OVER SJØEN",80,1,14,{{1000,320},{1420,330},{1720,560},{1640,900},{1290,960},{1240,1260},{1600,1420},{1560,1720},{1130,1740},{880,1440},{560,1620},{310,1330},{480,960},{420,520}},
  {0xff2a6a8e,0xff2f7396,0xffb98a58,0xff7a3b2c,0xffeadfca,0xffd8b07c,0xff2a6a8e,0xff6d5138,0xffbfe6f5,0xffffb52e,0xffff7a1e,0xfff4f4f4,0xff22252c,0xffa9794a},
  0xfff3cfa6,0xff5a6fb0,0xffffc489,0xff7a6488,0xff4d5470,0,{O_CABIN,O_LAMP,O_BARREL,O_LAMP},70,3},
 {"NORDLYSET","NATTKJØRING UNDER HIMMELLYS",86,0,16,{{1720,1300},{1690,1650},{1330,1720},{1180,1400},{860,1330},{700,1660},{350,1600},{310,1180},{640,960},{420,640},{600,310},{980,360},{1090,740},{1380,840},{1440,420},{1740,560}},
  {0xff27405c,0xff2c4766,0xff4a4f72,0xff35e0b0,0xff8a5cf0,0xffb8a8ff,0xff16304f,0xff35557a,0xff62c8e8,0xffffd23e,0xffff8a2e,0xfff4f4f4,0xff22252c,0xffa9794a},
  0xff24365a,0xff070b20,0xff2b4470,0xff1a2744,0xff31496c,1,{O_SNOWPINE,O_CRYSTAL,O_CABIN,O_SNOWPINE},150,4}};
static const int trk_boost[4][3]={{160,430,0},{330,520,0},{70,400,650},{250,520,0}};
static u8*map;static u32 pal[256],bg[BGH][BGW],mini[64*64];
static const TrackDef*T;static int N,curtrk=-1;static float cx[MAXN],cy[MAXN],ca[MAXN],curv[MAXN];
typedef struct{float x,y;int t;}Obj;static Obj objs[200];static int nobjs;
typedef struct{float x,y;int t;}Crate;static Crate crates[24];static int ncrates;static Crate berries[80];static int nberries;
static float hash2(int x,int y){u32 h=x*374761393u+y*668265263u;h=(h^(h>>13))*1274126177u;return ((h^(h>>16))&0xffff)/65536.f;}
static float noise(float x,float y){int i=floorf(x),j=floorf(y);x-=i;y-=j;x=x*x*(3-2*x);y=y*y*(3-2*y);
  float a=hash2(i,j),b=hash2(i+1,j),c=hash2(i,j+1),d=hash2(i+1,j+1);return a+(b-a)*x+(c-a)*y+(a-b-c+d)*x*y;}
static int surf(float x,float y){int i=x,j=y;if(i<0||j<0||i>=MS||j>=MS)return M_OUT;return map[j*MS+i]>>3;}
static int wrapi(int i){i%=N;return i<0?i+N:i;}
// sideposisjon: normalvektor peker til hoeyre for kjoereretningen
static void trackpos(int i,float lat,float*x,float*y){i=wrapi(i);*x=cx[i]-sinf(ca[i])*lat;*y=cy[i]+cosf(ca[i])*lat;}
static void track_load(int id){
  if(id==curtrk){for(int i=0;i<ncrates;i++)crates[i].t=0;for(int i=0;i<nberries;i++)berries[i].t=0;return;}
  curtrk=id;T=&tracks[id];int np=T->npt;static float px[20000],py[20000];int n=0;
  for(int k=0;k<np;k++)for(int s=0;s<400;s++){float t=s/400.f,t2=t*t,t3=t2*t,v[2];
    for(int a=0;a<2;a++){float p0=T->pt[(k+np-1)%np][a],p1=T->pt[k][a],p2=T->pt[(k+1)%np][a],p3=T->pt[(k+2)%np][a];
      v[a]=.5f*(2*p1+(p2-p0)*t+(2*p0-5*p1+4*p2-p3)*t2+(3*p1-p0-3*p2+p3)*t3);}
    px[n]=v[0];py[n++]=v[1];}
  float len=0;for(int i=0;i<n;i++)len+=hypotf(px[(i+1)%n]-px[i],py[(i+1)%n]-py[i]);
  N=len/8;if(N>MAXN)N=MAXN;float st=len/N,acc=0,want=0;int o=0;
  for(int i=0;i<n&&o<N;i++){float d=hypotf(px[(i+1)%n]-px[i],py[(i+1)%n]-py[i]);while(want<=acc+d&&o<N){float t=(want-acc)/d;
      cx[o]=px[i]+(px[(i+1)%n]-px[i])*t;cy[o++]=py[i]+(py[(i+1)%n]-py[i])*t;want+=st;}acc+=d;}
  for(int i=0;i<N;i++){int a=wrapi(i-2),b=wrapi(i+2);ca[i]=atan2f(cy[b]-cy[a],cx[b]-cx[a]);}
  for(int i=0;i<N;i++)curv[i]=wrapa(ca[wrapi(i+6)]-ca[wrapi(i-6)]);
  // avstandsfelt
  int R=T->hw+75;int*D=malloc(MS*MS*4);uint16_t*I=malloc(MS*MS*2);if(!map)map=malloc(MS*MS);
  for(int i=0;i<MS*MS;i++)D[i]=1<<28;
  for(int i=0;i<N;i++){int X=cx[i],Y=cy[i];for(int y=Y-R;y<=Y+R;y++){if(y<0||y>=MS)continue;int dy=(y-Y)*(y-Y);
      for(int x=X-R;x<=X+R;x++){if(x<0||x>=MS)continue;int d=dy+(x-X)*(x-X);if(d<D[y*MS+x]){D[y*MS+x]=d;I[y*MS+x]=i;}}}}
  float hw=T->hw;
  for(int y=0;y<MS;y++)for(int x=0;x<MS;x++){int k=y*MS+x,m;float d=D[k]<(1<<28)?sqrtf(D[k]):999;int i=D[k]<(1<<28)?I[k]:0;
    float nz=hash2(x>>1,y>>1);int s=nz*3;
    if(d<hw-9){m=M_ROAD;float lat=(x-cx[i])*-sinf(ca[i])+(y-cy[i])*cosf(ca[i]);
      if(T->wall){s=((int)(i*st)/20*7+(int)((lat+200)/40)*3)%5;if((i*8)%20<2||fabsf(fmodf(lat+200,40))<1.5f)s=7;}
      else{s=nz*2+noise(x*.03f,y*.03f)*3;if(fabsf(lat)<2.5f&&i%8<4)m=M_LINE;}
      if(id==1&&noise(x*.009f+5,y*.009f)>.66f)m=M_ICE,s=noise(x*.05f,y*.2f)*6;
      if(i<5){m=(((int)(lat+200)/10)+((int)(((x-cx[0])*cosf(ca[0])+(y-cy[0])*sinf(ca[0])+100)/10)))&1?M_CHKA:M_CHKB;s=0;}
      for(int b=0;b<3;b++)if(trk_boost[id][b]){int q=i-trk_boost[id][b]*N/800;float bl=(b&1)?-hw*.4f:hw*.4f;
        if(q>=0&&q<10&&fabsf(lat-bl)<26){m=((int)(q*8+100-fabsf(lat-bl))/12)&1?M_BOOST:M_BOOST2;s=0;}}
    }else if(d<hw){m=(i/5)&1?M_CURBA:M_CURBB;s=0;}
    else{m=M_ROUGH;s=nz*3+noise(x*.02f,y*.02f)*4;if(((x>>6)+(y>>6))&1)m=M_OUT;
      if(T->wall){m=d<hw+10?M_SHORE:M_WATER;s=m==M_WATER?(noise(x*.02f,y*.07f)>.72f?7:nz*2):nz*3;}
      else if(d>hw+32){float w=noise(x*.0042f+id*9,y*.0042f+3);float lim=id==0?.60f:.70f;
        if(w>lim){m=M_WATER;s=noise(x*.02f,y*.07f)>.72f?7:nz*2;}else if(w>lim-.025f)m=M_SHORE;}}
    map[k]=m<<3|(s&7);}
  for(int m=0;m<32;m++)for(int s=0;s<8;s++)pal[m*8+s]=m<M_N?shade(T->mat[m],m==M_WATER&&s==7?1.35f:s==7?.72f:.93f+s*.028f):0xffff00ff;
  // pynt
  rs=991+id*77;nobjs=0;for(int tr=0;tr<9000&&nobjs<T->nobj;tr++){int x=40+rnd()%(MS-80),y=40+rnd()%(MS-80),k=y*MS+x;
    int ty=T->obj[rnd()%4];float d=D[k]<(1<<28)?sqrtf(D[k]):999;
    if(T->wall){int i=rnd()%N;float fx,fy;trackpos(i,(rnd()&1?1:-1)*(hw+(ty==O_CABIN?48:14)),&fx,&fy);x=fx;y=fy;if(x<0||y<0||x>=MS||y>=MS)continue;
      k=y*MS+x;d=D[k]<(1<<28)?sqrtf(D[k]):999;if(d<hw+10)continue;}
    else if(d<hw+(ty==O_CABIN?55:32)||map[k]>>3==M_WATER||(d>500&&rnd()%3))continue;
    int ok=1;for(int j=0;j<nobjs;j++)if(hypotf(objs[j].x-x,objs[j].y-y)<(ty==O_CABIN?90:38))ok=0;
    if(ok)objs[nobjs++]=(Obj){x,y,ty};}
  ncrates=0;for(int r=0;r<4;r++)for(int j=0;j<4;j++){float x,y;trackpos(N*(r*2+1)/8+4,(j-1.5f)*hw*.42f,&x,&y);crates[ncrates++]=(Crate){x,y,0};}
  nberries=0;for(int g=0;g<9;g++){float l=((g*5)%3-1)*hw*.45f;for(int j=0;j<6;j++){float x,y;trackpos(N*(g+1)/10+j*4+12,l,&x,&y);berries[nberries++]=(Crate){x,y,0};}}
  // minikart
  for(int y=0;y<64;y++)for(int x=0;x<64;x++){int mn=1<<28;for(int b=0;b<32;b+=8)for(int a=0;a<32;a+=8){int d=D[(y*32+b)*MS+x*32+a];if(d<mn)mn=d;}
    float d=mn<(1<<28)?sqrtf(mn):999;mini[y*64+x]=d<48?0xfff4f1e6:d<88?0xff1c2230:0;}
  free(D);free(I);
  // himmel og fjell
  for(int x=0;x<BGW;x++){float a=x*2*PI/BGW,r1=0,r2=0;
    r1=34+13*sinf(a*3+id)+9*sinf(a*7+id*2)+6*sinf(a*17)+3.5f*sinf(a*41)+2*sinf(a*83);r2=17+7*sinf(a*4+2+id)+5*sinf(a*11)+3*sinf(a*29+1)+1.2f*sinf(a*71);
    for(int y=0;y<BGH;y++){int h=BGH-1-y;u32 c=mix(T->sky1,T->sky0,h*256/BGH);
      if(T->night){if(hash2(x,y)>.9965f)c=0xffe8ecff;
        float cu=52+15*sinf(a*2+1)+8*sinf(a*5)+4*sinf(a*13),g=(h-cu)/26;if(g>0&&g<1){float in=(1-g)*(.55f+.45f*sinf(a*60+3*sinf(a*9)))*(.6f+.4f*sinf(a*3));if(in>0)c=mix(c,mix(0xff40ffb0,0xffb060ff,g*256),in*220);}}
      else{float dx=x-1500,dy=h-70;float ds=dx*dx+dy*dy;if(ds<120)c=0xfffff6cf;else if(ds<1500)c=mix(c,0xfffff0c0,(1500-ds)*110/1500);
        float cl=noise((x<BGW/2?x:BGW-x)*.012f,h*.09f+id*7);if(cl>.62f&&h>38)c=mix(c,0xffffffff,clampf((cl-.62f)*900,0,170));}
      if(h<r1){float sn=r1-h;c=sn<7+4*sinf(x*.31f)+3*sinf(x*.13f)&&r1>33?(T->night?0xff7f92b8:0xfff3f7fb):T->mt0;if((sinf(x*.05f+h*.12f)>.3f))c=shade(c,.9f);}
      if(h<r2)c=shade(T->mt1,.85f+.15f*((x+h)&1));
      if(h<9)c=mix(c,T->fog,(9-h)*24);bg[y][x]=c;}}
}
