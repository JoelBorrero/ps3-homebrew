// Fjordrally - grafikk: rammebuffer, font, liten raytracer for sprites
#pragma once
#include <SDL.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define W 400
#define H 240
#define PI 3.14159265f
typedef uint32_t u32; typedef uint8_t u8;
static u32 fb[W*H];
static u32 rs=12345;
static u32 rnd(void){rs^=rs<<13;rs^=rs>>17;rs^=rs<<5;return rs;}
static float frnd(void){return (rnd()&0xffff)/65536.f;}
static float clampf(float v,float a,float b){return v<a?a:v>b?b:v;}
static float wrapa(float a){while(a>PI)a-=2*PI;while(a<-PI)a+=2*PI;return a;}
static u32 mix(u32 a,u32 b,int t){ // t 0..256
  u32 rb=(((a&0xff00ff)*(256-t)+(b&0xff00ff)*t)>>8)&0xff00ff;
  u32 g=(((a&0xff00)*(256-t)+(b&0xff00)*t)>>8)&0xff00; return 0xff000000|rb|g;}
static u32 shade(u32 c,float s){int r=(c>>16&255)*s,g=(c>>8&255)*s,b=(c&255)*s;
  if(r>255)r=255;if(g>255)g=255;if(b>255)b=255;return 0xff000000|r<<16|g<<8|b;}
static void rect(int x,int y,int w,int h,u32 c){
  int x1=x+w,y1=y+h;if(x<0)x=0;if(y<0)y=0;if(x1>W)x1=W;if(y1>H)y1=H;
  for(int j=y;j<y1;j++)for(int i=x;i<x1;i++)fb[j*W+i]=c;}
static void rect_a(int x,int y,int w,int h,u32 c,int a){
  int x1=x+w,y1=y+h;if(x<0)x=0;if(y<0)y=0;if(x1>W)x1=W;if(y1>H)y1=H;
  for(int j=y;j<y1;j++)for(int i=x;i<x1;i++)fb[j*W+i]=mix(fb[j*W+i],c,a);}
static void frame(int x,int y,int w,int h,u32 c){rect(x,y,w,1,c);rect(x,y+h-1,w,1,c);rect(x,y,1,h,c);rect(x+w-1,y,1,h,c);}

// 5x7-font, kolonner, bit0 oeverst. ASCII 32..90 + ÆØÅ
static const u8 font[62][5]={
{0,0,0,0,0},{0,0,0x5f,0,0},{0,7,0,7,0},{0x14,0x7f,0x14,0x7f,0x14},{0x24,0x2a,0x7f,0x2a,0x12},{0x23,0x13,8,0x64,0x62},{0x36,0x49,0x55,0x22,0x50},{0,0,7,0,0},
{0,0x1c,0x22,0x41,0},{0,0x41,0x22,0x1c,0},{0x14,8,0x3e,8,0x14},{8,8,0x3e,8,8},{0,0x50,0x30,0,0},{8,8,8,8,8},{0,0x60,0x60,0,0},{0x20,0x10,8,4,2},
{0x3e,0x51,0x49,0x45,0x3e},{0,0x42,0x7f,0x40,0},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4b,0x31},{0x18,0x14,0x12,0x7f,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3c,0x4a,0x49,0x49,0x30},{1,0x71,9,5,3},{0x36,0x49,0x49,0x49,0x36},{6,0x49,0x49,0x29,0x1e},
{0,0x36,0x36,0,0},{0,0x56,0x36,0,0},{8,0x14,0x22,0x41,0},{0x14,0x14,0x14,0x14,0x14},{0,0x41,0x22,0x14,8},{2,1,0x51,9,6},{0x32,0x49,0x79,0x41,0x3e},
{0x7e,0x11,0x11,0x11,0x7e},{0x7f,0x49,0x49,0x49,0x36},{0x3e,0x41,0x41,0x41,0x22},{0x7f,0x41,0x41,0x22,0x1c},{0x7f,0x49,0x49,0x49,0x41},{0x7f,9,9,9,1},{0x3e,0x41,0x49,0x49,0x7a},{0x7f,8,8,8,0x7f},{0,0x41,0x7f,0x41,0},{0x20,0x40,0x41,0x3f,1},{0x7f,8,0x14,0x22,0x41},{0x7f,0x40,0x40,0x40,0x40},{0x7f,2,0xc,2,0x7f},{0x7f,4,8,0x10,0x7f},{0x3e,0x41,0x41,0x41,0x3e},{0x7f,9,9,9,6},{0x3e,0x41,0x51,0x21,0x5e},{0x7f,9,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},{1,1,0x7f,1,1},{0x3f,0x40,0x40,0x40,0x3f},{0x1f,0x20,0x40,0x20,0x1f},{0x3f,0x40,0x38,0x40,0x3f},{0x63,0x14,8,0x14,0x63},{7,8,0x70,8,7},{0x61,0x51,0x49,0x45,0x43},
{0x7e,0x11,0x7f,0x49,0x41},{0x5e,0x31,0x49,0x46,0x3d},{0x70,0x2a,0x2d,0x2a,0x70}};
static int glyph(const char**s){int c=(u8)*(*s)++;
  if(c==0xc3){int d=(u8)*(*s)++;if(d>=0xa0)d-=0x20;return d==0x86?59:d==0x98?60:61;}
  if(c>='a'&&c<='z')c-=32;if(c<32||c>90)c=32;return c-32;}
static int textw(const char*s,int k){int n=0;while(*s){glyph(&s);n++;}return n?n*6*k-k:0;}
static void text0(int x,int y,int k,u32 c,const char*s){while(*s){int g=glyph(&s);
  for(int i=0;i<5;i++)for(int j=0;j<7;j++)if(font[g][i]>>j&1)rect(x+i*k,y+j*k,k,k,c);x+=6*k;}}
static void text(int x,int y,int k,u32 c,const char*s){int o=k>2?k/2+1:1;text0(x+o,y+o,k,0xff10141f,s);text0(x,y,k,c,s);}
static void textc(int x,int y,int k,u32 c,const char*s){text(x-textw(s,k)/2,y,k,c,s);}

// ---------- raytracer ----------
enum{ELL,BOX,CYLX,CONE,CYLY};
typedef struct{int t;float c[3],r[3];u32 col;}Prim;
typedef struct{int n;Prim p[48];}Model;
typedef struct{int n;float ppu;u32*px;}Spr; // n*n piksler, fot paa rad FOOT*n
#define FOOT 0.84f
static void add(Model*m,int t,float x,float y,float z,float a,float b,float c,u32 col){
  if(m->n<48)m->p[m->n++]=(Prim){t,{x,y,z},{a,b,c},col};}
static void add2(Model*m,int t,float x,float y,float z,float a,float b,float c,u32 col){add(m,t,x,y,z,a,b,c,col);add(m,t,-x,y,z,a,b,c,col);}
static float hit(const Prim*p,const float*o,const float*d,float*nn){
  float q[3]={o[0]-p->c[0],o[1]-p->c[1],o[2]-p->c[2]};
  if(p->t==ELL){float a=0,b=0,c=-1;for(int i=0;i<3;i++){float ir=1/p->r[i],oo=q[i]*ir,dd=d[i]*ir;a+=dd*dd;b+=oo*dd;c+=oo*oo;}
    float D=b*b-a*c;if(D<0)return 1e9;float t=(-b-sqrtf(D))/a;
    for(int i=0;i<3;i++)nn[i]=(q[i]+d[i]*t)/(p->r[i]*p->r[i]);return t;}
  if(p->t==BOX){float t0=-1e9,t1=1e9;int ax=0;for(int i=0;i<3;i++){float dd=fabsf(d[i])<1e-6f?1e-6f:d[i];
      float a=(-p->r[i]-q[i])/dd,b=(p->r[i]-q[i])/dd;if(a>b){float s=a;a=b;b=s;}if(a>t0){t0=a;ax=i;}if(b<t1)t1=b;}
    if(t0>t1)return 1e9;nn[0]=nn[1]=nn[2]=0;nn[ax]=d[ax]>0?-1:1;return t0;}
  if(p->t==CYLX||p->t==CYLY){int A=p->t==CYLX?0:1,B=1-A;float R=p->r[B],L=p->r[A];float best=1e9;
    float a=d[B]*d[B]+d[2]*d[2],b=q[B]*d[B]+q[2]*d[2],c=q[B]*q[B]+q[2]*q[2]-R*R,D=b*b-a*c;
    if(D>=0&&a>1e-9f){float t=(-b-sqrtf(D))/a,x=q[A]+d[A]*t;if(fabsf(x)<=L){best=t;nn[A]=0;nn[B]=q[B]+d[B]*t;nn[2]=q[2]+d[2]*t;}}
    if(fabsf(d[A])>1e-6f){float s=d[A]>0?-1:1,t=(s*L-q[A])/d[A],u=q[B]+d[B]*t,v=q[2]+d[2]*t;
      if(t<best&&u*u+v*v<=R*R){best=t;nn[A]=s;nn[B]=nn[2]=0;}}
    return best;}
  float k=p->r[0]/p->r[1],yt=p->r[1]-q[1],k2=k*k; // kjegle: spiss oppe
  float a=d[0]*d[0]+d[2]*d[2]-k2*d[1]*d[1],b=q[0]*d[0]+q[2]*d[2]+k2*yt*d[1],c=q[0]*q[0]+q[2]*q[2]-k2*yt*yt;
  float D=b*b-a*c;if(D<0||fabsf(a)<1e-9f)return 1e9;float sd=sqrtf(D),t0=(-b-sd)/a,t1=(-b+sd)/a;if(t0>t1){float s=t0;t0=t1;t1=s;}
  for(int i=0;i<2;i++){float t=i?t1:t0,y=q[1]+d[1]*t;if(t>0&&y>=0&&y<=p->r[1]){float x=q[0]+d[0]*t,z=q[2]+d[2]*t;
    nn[0]=x;nn[2]=z;nn[1]=k*sqrtf(x*x+z*z);return t;}}
  return 1e9;}
static Spr render(const Model*m,float th,int n,float ext){
  Spr s={n,n/ext,calloc(n*n,4)};float pt=0.30f,sp=sinf(pt),cp=cosf(pt),st=sinf(th),ct=cosf(th);
  float f[3]={st*cp,-sp,ct*cp},r[3]={ct,0,-st},u[3]={st*sp,cp,ct*sp},L[3];
  for(int i=0;i<3;i++)L[i]=0.35f*r[i]+(i==1?0.85f:0)-0.5f*f[i];
  float ll=sqrtf(L[0]*L[0]+L[1]*L[1]+L[2]*L[2]);for(int i=0;i<3;i++)L[i]/=ll;
  for(int j=0;j<n;j++)for(int i=0;i<n;i++){
    float px=(i+.5f-n/2.f)/s.ppu,py=(n*FOOT-j-.5f)/s.ppu,o[3],best=1e8,bn[3]={0,1,0},nn[3];u32 col=0;
    for(int k=0;k<3;k++)o[k]=r[k]*px+u[k]*py-f[k]*200;
    for(int k=0;k<m->n;k++){float t=hit(&m->p[k],o,f,nn);if(t<best){best=t;col=m->p[k].col;memcpy(bn,nn,12);}}
    if(!col)continue;
    float l=sqrtf(bn[0]*bn[0]+bn[1]*bn[1]+bn[2]*bn[2])+1e-9f,df=(bn[0]*L[0]+bn[1]*L[1]+bn[2]*L[2])/l;if(df<0)df=0;
    float v=0.42f+0.72f*df;v=floorf(v*9+((i^j)&1)*.5f)/9;u32 c=shade(col,v);if(df>.965f)c=mix(c,0xffffffff,90);
    s.px[j*n+i]=c;}
  // omriss
  for(int j=0;j<n;j++)for(int i=0;i<n;i++)if(!s.px[j*n+i]){int e=0;
    if(i&&s.px[j*n+i-1]>0xff000001u)e=1;if(i<n-1&&s.px[j*n+i+1]>0xff000001u)e=1;
    if(j&&s.px[(j-1)*n+i]>0xff000001u)e=1;if(j<n-1&&s.px[(j+1)*n+i]>0xff000001u)e=1;
    if(e)s.px[j*n+i]=0xff000001u;}
  return s;}
typedef struct{int x,y,w,h;}View;
static void blit(const View*v,const Spr*s,float sx,float sy,float k,int mir,int fog,u32 fc){
  float sz=s->n*k;if(sz<2||sz>900)return;int x0=(int)floorf(sx-sz/2),y0=(int)floorf(sy-sz*FOOT),n=(int)sz;
  int st=(s->n<<16)/n;int a=x0<0?-x0:0,b=x0+n>v->w?v->w-x0:n,c=y0<0?-y0:0,e=y0+n>v->h?v->h-y0:n;
  for(int j=c;j<e;j++){const u32*src=s->px+((j*st)>>16)*s->n;u32*d=fb+(v->y+y0+j)*W+v->x+x0;
    for(int i=a;i<b;i++){int q=(i*st)>>16;u32 p=src[mir?s->n-1-q:q];if(p)d[i]=fog?mix(p,fc,fog):p;}}}
