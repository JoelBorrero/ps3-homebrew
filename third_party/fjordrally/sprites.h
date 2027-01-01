// Fjordrally - modeller for figurer, gjenstander og pynt
#pragma once
#include "track.h"
#define NCH 8
#define NANG 13
typedef struct{const char*name,*kind;u32 body,trim;float spd,acc,hnd;}Char;
static const Char chars[NCH]={
 {"ELGAR","ELG",0xff2f7d4f,0xfff0c040,1.030f,.0135f,.94f},{"LUNA","LUNDE",0xfff07a28,0xff2a3a66,.985f,.0195f,1.08f},
 {"RIKKE","REV",0xff3a5fc8,0xfff4f0e4,1.0f,.0170f,1.05f},{"BJØRG","BJØRN",0xffc23a3a,0xfff4f0e4,1.025f,.0140f,.96f},
 {"SELMA","SEL",0xff35b0b8,0xfffff0b0,.99f,.0185f,1.06f},{"ULRIK","ULV",0xff4a4e5c,0xffe0483c,1.015f,.0155f,1.0f},
 {"TROND","TROLL",0xff7a4a9c,0xff9ad04a,1.035f,.0130f,.92f},{"UGLA","UGLE",0xffe0b030,0xff6a4428,1.0f,.0175f,1.03f}};
static Spr kart[NCH][NANG],objspr[O_N];
enum{I_NONE,I_COFFEE,I_SNOW,I_HERRING,I_GULL,I_SWEATER,I_WAFFLE,I_SNOW3,I_WIND,I_SKI,I_N};
static const char*inames[I_N]={"","KAFFE","SNØBALL","SILD","MÅKE","ULLGENSER","VAFFEL","3 SNØBALL","NORDAVIND","SKI"};
static Spr berryspr,isp[I_N],cratespr[6],gullspr[NANG];
static const float oscale[O_N]={90,90,84,120,44,46,84,36,60};
static void eyes(Model*m,float x,float y,float z,float r){add2(m,ELL,x,y,z,r,r*1.2f,r*.7f,0xffffffff);add2(m,ELL,x,y,z+r*.55f,r*.55f,r*.7f,r*.4f,0xff14161e);}
static Model kartmodel(int c){Model m={0};u32 b=chars[c].body,t=chars[c].trim,dk=0xff2a2d36;
  add(&m,BOX,0,5.5f,0,7.5f,2,14,b);add(&m,ELL,0,6.5f,13,6.5f,3.6f,7,b);add(&m,BOX,0,8.6f,12,1.6f,2,6,t);
  add2(&m,ELL,9,6.5f,-1,3.2f,3,8,t);add(&m,BOX,0,11,-10,6.5f,5.5f,1.6f,dk);add(&m,BOX,0,8,-13,5,2.6f,3,0xff8f96a4);
  add2(&m,CYLX,5,8,-16.5f,1.5f,1.8f,1.8f,0xffc8ccd6);
  add2(&m,CYLX,11,4.6f,-10,3.2f,4.8f,4.8f,dk);add2(&m,CYLX,14.1f,4.6f,-10,.4f,2.4f,2.4f,t);
  add2(&m,CYLX,10.5f,4,11,2.4f,4.1f,4.1f,dk);add2(&m,CYLX,12.8f,4,11,.4f,2,2,t);
  add(&m,ELL,0,12,5,4,1.2f,1.4f,dk);
  u32 f,g;
  switch(c){
  case 0:f=0xff7a5236;g=0xffb08a60;add(&m,ELL,0,13,-4,6,7,5,f);add(&m,ELL,0,23,-2,5,5.4f,5,f);add(&m,ELL,0,21,4,3.8f,3.8f,5,g);add2(&m,ELL,1.6f,22,8.6f,.8f,.8f,.6f,dk);
    add2(&m,ELL,8.5f,30,-3,5.5f,2,2.6f,0xffe6d2a4);add2(&m,ELL,12.5f,33,-3,1.3f,3.6f,1.3f,0xffe6d2a4);add2(&m,ELL,8,33,-3,1.2f,3.2f,1.2f,0xffe6d2a4);add2(&m,ELL,6,25.5f,-3,2.6f,1.3f,1.2f,f);eyes(&m,2.6f,25.5f,2,1.3f);break;
  case 1:f=0xff23262f;g=0xfff6f4ee;add(&m,ELL,0,13,-4,6.4f,7.4f,5.6f,f);add(&m,ELL,0,12.5f,-1.8f,5,6,4.6f,g);add(&m,ELL,0,23,-3,5.6f,5.6f,5.4f,f);add2(&m,ELL,2.7f,22.6f,-.6f,3.1f,4,3.4f,g);
    add(&m,ELL,0,21.6f,5,1.9f,3.3f,4.6f,0xfff0622a);add(&m,ELL,0,22.4f,3,2,3.3f,2.2f,0xfff4c840);eyes(&m,3,24,2.2f,1);add2(&m,ELL,7,14,-3,1.6f,5,3,f);break;
  case 2:f=0xffe07830;g=0xfffbf3e6;add(&m,ELL,0,13,-4,5.5f,7,5,f);add(&m,ELL,0,12,-1.5f,3.8f,5.4f,3.6f,g);add(&m,ELL,0,23,-3,6,5,5,f);add2(&m,ELL,3.2f,21,0,3,2.6f,3,g);add(&m,ELL,0,21.4f,3,2.2f,2,4,f);add(&m,ELL,0,22,7,1,1,.8f,dk);
    add2(&m,CONE,4,25.8f,-3,2.4f,7,2,f);add(&m,ELL,8,15,-14,3,3.2f,6,f);add(&m,ELL,9,16.5f,-19,2.2f,2.4f,3,g);eyes(&m,2.4f,24.4f,1.4f,1.1f);break;
  case 3:f=0xff6b4630;g=0xffc79a6c;add(&m,ELL,0,14,-4,8,8.4f,6.4f,f);add(&m,ELL,0,25,-3,7,6.4f,6,f);add2(&m,ELL,5.4f,31,-3.6f,2.4f,2.4f,1.4f,f);add2(&m,ELL,5.4f,31,-2.8f,1.3f,1.4f,1,g);add(&m,ELL,0,23,3,3.4f,2.8f,2.8f,g);add(&m,ELL,0,24.4f,5.6f,1.4f,1,.8f,dk);eyes(&m,3,27,2.2f,1.2f);break;
  case 4:f=0xff9aa8b8;g=0xffdfe6ee;add(&m,ELL,0,13,-4,6.8f,7.6f,6,f);add(&m,ELL,0,12,-1.4f,5,6,4.6f,g);add(&m,ELL,0,23.5f,-3,6.4f,5.8f,6,f);add2(&m,ELL,1.8f,21.4f,3,2.2f,1.9f,2,g);add(&m,ELL,0,23,4.4f,1.2f,.9f,.8f,dk);eyes(&m,3,25,1.9f,1.5f);add2(&m,ELL,7.5f,12,1,2,1.4f,4,f);add2(&m,ELL,3,28,-5,1,.7f,1,0xff6a7888);break;
  case 5:f=0xff8d95a6;g=0xffe8ebf0;add(&m,ELL,0,13,-4,6.2f,7.6f,5.4f,f);add(&m,ELL,0,24,-3,5.8f,5.4f,5.2f,f);add2(&m,CONE,3.8f,27,-3,2.2f,7.5f,2,0xff5c6373);add(&m,ELL,0,22,3,2.7f,2.4f,4.4f,g);add(&m,ELL,0,23.2f,7,1.2f,1,.8f,dk);add2(&m,ELL,4.6f,21.4f,-1,2.3f,3,3,g);eyes(&m,2.5f,25.4f,1.4f,1);add(&m,CYLY,0,18.4f,-3.6f,5,1.3f,5,0xffe0483c);break;
  case 6:f=0xff86a35a;g=0xff5b4632;add(&m,ELL,0,13.5f,-4,7.6f,8,6,0xff8a5a34);add(&m,ELL,0,24.5f,-3,7,6.6f,6,f);add(&m,ELL,0,23,4.6f,2.3f,2.6f,4,0xffa2bd6e);add2(&m,ELL,8.4f,25,-3,3.4f,1.9f,1.2f,f);add(&m,CONE,0,28,-4,6,9,6,g);add2(&m,CONE,4.5f,27,-5,3.4f,7,3,g);eyes(&m,3,26.4f,2,1.6f);add2(&m,BOX,2,19.4f,2.4f,.6f,1.2f,.6f,0xfffff6d8);break;
  default:f=0xffa87848;g=0xfff2e2c2;add(&m,ELL,0,14,-4,7,8,6,f);add(&m,ELL,0,13,-1.4f,5,6.4f,4.6f,g);add(&m,ELL,0,24.5f,-3,7,6,5.6f,f);add2(&m,ELL,3,24.6f,.8f,3.3f,3.6f,2,g);add2(&m,CONE,5,28,-3.4f,2,5,2,0xff6a4428);add2(&m,ELL,7.6f,14,-4,1.6f,5.6f,3.6f,0xff6a4428);
    add2(&m,ELL,3,25,2.4f,2,2.2f,1,0xffffc83a);add2(&m,ELL,3,25,3.2f,1.1f,1.3f,.8f,dk);add(&m,ELL,0,22,3,1.1f,2,1.6f,0xffe89030);}
  return m;}
static Model objmodel(int o){Model m={0};u32 g=0xff2f6b3c,br=0xff6a4a30,sn=0xfff4f8fc;switch(o){
  case O_PINE:case O_SNOWPINE:{add(&m,CYLY,0,6,0,3.5f,6,3.5f,br);for(int i=0;i<4;i++){float y=9+i*15,r=22-i*4.6f;add(&m,CONE,0,y,0,r,26-i*1.5f,r,shade(g,1+.09f*i));if(o==O_SNOWPINE)add(&m,CONE,0,y+9,0,r*.70f,18-i,r*.70f,sn);}break;}
  case O_BIRCH:add(&m,CYLY,0,17,0,2.6f,17,2.6f,0xfff0ece0);add(&m,CYLY,0,12,0,2.75f,1.2f,2.75f,0xff34343c);add(&m,CYLY,.2f,22,0,2.75f,1,2.75f,0xff34343c);
    add(&m,ELL,0,50,0,17,20,17,0xff8cbf4a);add(&m,ELL,-10,42,4,12,12,12,0xff7db042);add(&m,ELL,11,44,3,12,13,12,0xff9acb58);add(&m,ELL,2,62,2,10,10,10,0xffa6d463);break;
  case O_CABIN:add(&m,BOX,0,17,0,32,17,22,0xffb03a2e);add2(&m,BOX,32,17,-22,1.8f,17,1.8f,sn);for(int i=0;i<9;i++)add(&m,BOX,0,35+i*2.4f,0,36-i*.4f,1.3f,26-i*2.9f,i%2?0xff4d5a4a:0xff566452);
    add(&m,BOX,0,12,-22.3f,6,12,.8f,0xfff0ead8);add(&m,BOX,0,11,-22.8f,4.6f,10.6f,.8f,0xff2e4a68);add2(&m,BOX,19,19,-22.3f,7,7,.8f,sn);add2(&m,BOX,19,19,-22.8f,5.4f,5.4f,.8f,0xffffdf8a);add2(&m,BOX,19,19,-23.4f,.7f,5.4f,.5f,sn);add(&m,BOX,18,56,4,4,9,4,0xff6d6a70);break;
  case O_ROCK:add(&m,ELL,0,6,0,16,14,13,0xff8a8f98);add(&m,ELL,-9,4,-5,9,9,9,0xff7a7f8a);add(&m,ELL,8,8,-3,9,11,8,0xff989da6);break;
  case O_SNOWMAN:add(&m,ELL,0,9,0,11,10,11,sn);add(&m,ELL,0,22,0,8,7.4f,8,sn);add(&m,ELL,0,32,0,5.8f,5.6f,5.8f,sn);add(&m,CYLY,0,37,0,6.6f,.8f,6.6f,0xff24262e);add(&m,CYLY,0,40.5f,0,4.4f,3.6f,4.4f,0xff24262e);
    add(&m,ELL,0,31.4f,-7,1,1,4,0xffee7a28);add2(&m,ELL,2.2f,33.4f,-5.2f,.9f,.9f,.7f,0xff14161e);add(&m,CYLY,0,27.4f,0,6.4f,1.4f,6.4f,0xffd0403a);add2(&m,BOX,11,24,0,5,.6f,.6f,br);break;
  case O_LAMP:add(&m,CYLY,0,28,0,1.5f,28,1.5f,0xff2c3340);add(&m,CYLY,0,2,0,4,2,4,0xff2c3340);add(&m,ELL,0,60,0,6,7,6,0xffffe9a0);add(&m,CONE,0,64,0,7,6,7,0xff2c3340);break;
  case O_BARREL:add(&m,CYLY,0,13,0,10,13,10,0xffa06a3a);add(&m,CYLY,0,6,0,10.5f,1.3f,10.5f,0xff50545e);add(&m,CYLY,0,20,0,10.5f,1.3f,10.5f,0xff50545e);break;
  default:add(&m,CONE,0,0,0,9,46,9,0xff66e0e8);add(&m,CONE,-9,0,3,6,28,6,0xffa87cf6);add(&m,CONE,9,0,2,6,32,6,0xff52c0f0);}
  return m;}
static Model itemmodel(int i){Model m={0};switch(i){
  case I_COFFEE:add(&m,CYLY,0,10,0,8,9,8,0xffe8483c);add(&m,CYLY,0,11,0,8.3f,1.4f,8.3f,0xfff8f4ea);add(&m,CYLY,0,18.7f,0,6.6f,.6f,6.6f,0xff4a2a18);add(&m,ELL,10,10,0,3.4f,5,1.6f,0xffe8483c);add(&m,ELL,-2,24,0,1.4f,3,1.4f,0xffe8eef4);add(&m,ELL,3,26,0,1.2f,3,1.2f,0xffe8eef4);break;
  case I_SNOW:add(&m,ELL,0,11,0,11,11,11,0xffe8f4ff);add(&m,ELL,-4,15,-6,4,4,4,0xffffffff);break;
  case I_HERRING:add(&m,ELL,0,8,0,13,6,4,0xff7fa6c8);add(&m,ELL,0,6,-.8f,11.6f,4,4,0xffe6eef4);add(&m,CONE,14,3,0,5,10,2,0xff5b83a8);add(&m,ELL,-8.6f,9.4f,-3,1.7f,1.7f,1,0xffffffff);add(&m,ELL,-8.6f,9.4f,-3.8f,.8f,.9f,.6f,0xff14161e);break;
  case I_GULL:add(&m,ELL,0,10,0,4.4f,4.2f,9,0xfff6f8fa);add(&m,ELL,0,13.4f,8,3.2f,3.2f,3.4f,0xfff6f8fa);add(&m,ELL,0,12.6f,12.4f,1,1,2.6f,0xfff2b02a);add2(&m,ELL,8.4f,13,0,7,1.2f,3.6f,0xffa8b4c2);add2(&m,ELL,15,12.4f,-1,3,1,2.4f,0xff2a2e38);add2(&m,ELL,1.9f,14.6f,9.6f,.8f,.8f,.8f,0xff14161e);break;
  case I_WAFFLE:for(int k=0;k<5;k++){float a=k*2*PI/5+PI/2,x=cosf(a)*6.4f,y=13+sinf(a)*6.4f;add(&m,ELL,x,y,0,5.6f,5.6f,2.4f,0xffe2a748);add(&m,ELL,x,y,-1.6f,3,3,1.6f,0xffb87828);}add(&m,ELL,0,13,-1.4f,4,4,2.2f,0xffc8303c);add(&m,ELL,1,14,-3,2.2f,2,1.4f,0xfffff6e4);break;
  case I_SNOW3:add2(&m,ELL,8,7.5f,0,7.5f,7.5f,7.5f,0xffe8f4ff);add(&m,ELL,0,19.5f,0,7.5f,7.5f,7.5f,0xffffffff);break;
  case I_WIND:add(&m,ELL,0,14,0,9,7,6,0xffb8d8f0);add2(&m,ELL,8,11,0,6,5,5,0xff9cc4e4);add2(&m,ELL,3,15,-5.6f,1.3f,1.7f,.8f,0xff14161e);add(&m,ELL,0,10.6f,-6,2,2,1,0xff2a4a70);for(int k=0;k<3;k++)add(&m,BOX,(k-1)*7,3.4f-(k==1?2:0),-3,3,.7f,.7f,0xffffffff);break;
  case I_SKI:add2(&m,BOX,4,12,0,1.9f,12,.8f,0xffd8403a);add2(&m,ELL,4,24,-.6f,1.9f,3,1,0xffd8403a);add2(&m,BOX,4,11,-.9f,2,2.2f,.8f,0xff20242e);add2(&m,BOX,10,11,0,.5f,10,.5f,0xffd8dce4);add2(&m,ELL,10,3,0,1.8f,.7f,1.4f,0xff20242e);break;
  default:add(&m,BOX,0,11,0,8,9.6f,3,0xff2c4f9c);add2(&m,BOX,11.6f,14.5f,0,3.4f,5.4f,2.6f,0xff2c4f9c);add(&m,BOX,0,14,-.3f,8.2f,1.2f,3.1f,0xfff4f2ea);add(&m,BOX,0,8,-.3f,8.2f,1,3.1f,0xfff4f2ea);for(int k=-2;k<3;k++)add(&m,BOX,k*3.3f,11,-.3f,.8f,.9f,3.1f,0xffe8483c);add(&m,CYLY,0,21,0,3.4f,1.2f,3,0xfff4f2ea);}
  return m;}
static Model cratemodel(void){Model m={0};u32 w=0xffd89a50,k=0xff8a5426; // matpakke-kasse
  add(&m,BOX,0,11,0,10,9,10,w);for(int a=-1;a<2;a+=2){add(&m,BOX,0,11+a*8.4f,0,10.6f,1.4f,10.6f,k);for(int b=-1;b<2;b+=2)add(&m,BOX,a*9.4f,11,b*9.4f,1.5f,9,1.5f,k);}
  add(&m,ELL,0,11,0,8,8,13,0xffe8483c);add(&m,ELL,0,11,0,13,8,8,0xffe8483c);add(&m,ELL,0,11,0,3,3,14.4f,0xfffff4d0);add(&m,ELL,0,11,0,14.4f,3,3,0xfffff4d0);return m;}
#define KEXT 52.f
static void sprites_init(void(*prog)(int,int)){
  for(int c=0;c<NCH;c++){Model m=kartmodel(c);for(int a=0;a<NANG;a++)kart[c][a]=render(&m,a*PI/12,112,KEXT);prog(c+1,NCH+2);}
  for(int o=0;o<O_N;o++){Model m=objmodel(o);objspr[o]=render(&m,0,o==O_CABIN?144:112,oscale[o]);}prog(NCH+1,NCH+2);
  for(int i=1;i<I_N;i++){Model m=itemmodel(i);isp[i]=render(&m,i==I_GULL?.6f:.25f,48,40);}
  {Model m=itemmodel(I_GULL);for(int a=0;a<NANG;a++)gullspr[a]=render(&m,a*PI/12,48,40);}
  {Model m={0};for(int i=0;i<3;i++){float a=i*2*PI/3+.5f;add(&m,ELL,cosf(a)*3.8f,8,sinf(a)*3.8f,4,4,4,0xffff9a2a);}add(&m,ELL,0,12.4f,0,4,4,4,0xffffb040);for(int i=0;i<3;i++)add(&m,ELL,(i-1)*4,4.6f,0,3,1.3f,3,0xff3f8a3c);berryspr=render(&m,.3f,32,24);}
  Model m=cratemodel();for(int i=0;i<6;i++)cratespr[i]=render(&m,i*PI/12,48,34);prog(NCH+2,NCH+2);}
