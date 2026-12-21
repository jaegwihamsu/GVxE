// GVxE - C++17 + SDL2
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
using std::string;

const int W=48,H=32,T=32,NB=320,NE=80,GW=10,GH=8;
enum{NADA,BROCA,ESTEIRA,MURO,TORRE,REATOR,TERMINAL,NUCLEO};
enum{FE,CU,P,CU3P,NR};
enum{C0,INI,INA,INB,PEGA,SOLTA,LIGA,SINC,SAI};
const int SZ[]={0,2,1,1,2,4,2,3},CUSTO[]={0,12,1,3,25,40,0,0};
const char*NOME[]={"","Drill","Conveyor","Wall","Turret","Reactor"};
const char*DICA[]={"Double-click: reactor (program) or terminal (pick cargo). Right button: demolish.",
 "Drill 2x2: place on a vein. Delivers to an adjacent conveyor or building.","Conveyor: drag to lay out the path.",
 "Wall: holds back the creatures.","Turret 2x2: uses Fe as ammo.","Reactor 4x4: program it, then feed it 3 Cu and 1 P."};
const char*RN[]={"Fe","Cu","P","Cu3P"};
const Uint32 RC[]={0xb9a080ff,0xe0743aff,0xe8e270ff,0x4fd0a0ff};
const char*SN[]={"NORILSK (Fe, Cu)","KOLA (Fe, P)","BAKU (Fe, refining)"};
const int LK[3][2]={{0,2},{1,2},{0,1}};
const int DX[]={1,0,-1,0},DY[]={0,1,0,-1};

struct Bd{int t,x,y,dir,link,item,filt,ok;float hp,cd,tm;int in[NR];unsigned char pd[2][80],pc[2][80];};
struct En{float x,y,hp;};
struct Sec{int ore[H][W],grid[H][W];char seen[H][W];Bd b[NB];En e[NE];int st[NR],fila;float fcd,sx,sy;};
struct World{Sec s[3];int cur,link[3];}w;

SDL_Renderer*R;TTF_Font*F,*FG;
int mx,my,tela=0,slot=1,tool=0,rot=0,rb=-1;bool clk,full=false,musica=true,livre=false;
float camx,camy,zoom=1,tempo=0,msgT=0,sfx=0,tiroT=0;string msg;
void aviso(const string&s){msg=s;msgT=3;sfx=.25f;}

void box(float x,float y,float a,float b,Uint32 c){SDL_SetRenderDrawColor(R,c>>24,c>>16,c>>8,c);SDL_FRect r{x,y,a,b};SDL_RenderFillRectF(R,&r);}
void line(float a,float b,float c,float d,Uint32 k){SDL_SetRenderDrawColor(R,k>>24,k>>16,k>>8,k);SDL_RenderDrawLineF(R,a,b,c,d);}
void disc(float x,float y,float r,Uint32 c){for(float d=-r;d<=r;d++){float h=std::sqrt(r*r-d*d);box(x-h,y+d,2*h,1,c);}}
void text(const string&s,float x,float y,Uint32 c=0xd8d0b8ff,TTF_Font*f=nullptr){
 if(s.empty())return;SDL_Color k{Uint8(c>>24),Uint8(c>>16),Uint8(c>>8),255};
 SDL_Surface*u=TTF_RenderUTF8_Solid(f?f:F,s.c_str(),k);SDL_Texture*t=SDL_CreateTextureFromSurface(R,u);
 SDL_FRect r{x,y,(float)u->w,(float)u->h};SDL_RenderCopyF(R,t,0,&r);SDL_DestroyTexture(t);SDL_FreeSurface(u);}
void panel(float x,float y,float a,float b,Uint32 c=0x23282aff){box(x,y,a,b,0x0b0c0cff);box(x+2,y+2,a-4,b-4,0x6b706aff);box(x+4,y+4,a-6,b-6,c);
 for(int i=0;i<4;i++)disc(x+8+(i%2)*(a-16),y+8+(i/2)*(b-16),2,0x9a9a8aff);}
bool btn(float x,float y,float a,float b,const string&s,bool on=false){
 bool h=mx>=x&&mx<x+a&&my>=y&&my<y+b;panel(x,y,a,b,on?0x7a2a1cff:h?0x46504eff:0x2a3032ff);text(s,x+10,y+b/2-8);
 if(h&&clk){clk=false;sfx=.08f;return true;}return false;}

// ---------- construções ----------
bool livreArea(Sec&s,int x,int y,int n){if(x<0||y<0||x+n>W||y+n>H)return false;for(int j=y;j<y+n;j++)for(int i=x;i<x+n;i++)if(s.grid[j][i])return false;return true;}
int put(Sec&s,int t,int x,int y,int dir){
 int n=SZ[t];if(!livreArea(s,x,y,n))return -1;
 int k=0;while(k<NB&&s.b[k].t)k++;if(k==NB)return -1;
 int ore=0;for(int j=y;j<y+n;j++)for(int i=x;i<x+n;i++)if(s.ore[j][i])ore=s.ore[j][i];
 if(t==BROCA&&!ore){aviso("The drill needs a vein");return -1;}
 if(s.st[FE]<CUSTO[t]){aviso("Not enough iron");return -1;}
 s.st[FE]-=CUSTO[t];Bd&b=s.b[k];memset(&b,0,sizeof b);b.t=t;b.x=x;b.y=y;b.dir=dir;
 b.hp=t==MURO?300:t==NUCLEO?900:120;if(t==BROCA)b.item=ore;if(t==TORRE)b.in[FE]=20;
 for(int j=y;j<y+n;j++)for(int i=x;i<x+n;i++)s.grid[j][i]=k+1;
 return k;}
void del(Sec&s,int k){Bd&b=s.b[k];for(int j=b.y;j<b.y+SZ[b.t];j++)for(int i=b.x;i<b.x+SZ[b.t];i++)s.grid[j][i]=0;b.t=0;}

void novo(){
 memset(&w,0,sizeof w);srand(SDL_GetTicks());
 for(int n=0;n<3;n++){Sec&s=w.s[n];
  auto veio=[&](int x,int y,int r){for(int j=0;j<5;j++)for(int i=0;i<6;i++)s.ore[y+j][x+i]=r+1;};
  veio(12,9,FE);veio(31,19,FE);if(n<2){veio(31,8,n?P:CU);veio(11,20,n?P:CU);}
  s.st[FE]=n==0?150:80;put(s,NUCLEO,22,14,0);s.sx=23.5f*T;s.sy=18.5f*T;}}

bool give(int sn,int k,int r){
 Sec&s=w.s[sn];Bd&b=s.b[k];
 if(b.t==ESTEIRA){if(b.item)return false;b.item=r+1;b.tm=0;return true;}
 if(b.t==NUCLEO){s.st[r]++;return true;}
 if(b.t==TORRE){if(r!=FE||b.in[FE]>30)return false;b.in[FE]+=5;return true;}
 if(b.t==REATOR){int need=r==CU?9:r==P?3:0;if(!b.ok||b.in[r]>=need)return false;b.in[r]++;return true;}
 if(b.t==TERMINAL&&w.link[b.link]){int o=LK[b.link][0]==sn?LK[b.link][1]:LK[b.link][0];
  for(Bd&q:w.s[o].b)if(q.t==TERMINAL&&q.link==b.link&&q.in[r]<50){q.in[r]++;return true;}}
 return false;}
bool eject(int sn,int k,int r){
 Sec&s=w.s[sn];Bd&b=s.b[k];int n=SZ[b.t];
 for(int i=0;i<n*4;i++){int d=i/n,o=i%n;
  int x=d==0?b.x+n:d==2?b.x-1:b.x+o,y=d==1?b.y+n:d==3?b.y-1:b.y+o;
  if(x<0||y<0||x>=W||y>=H||!s.grid[y][x])continue;int j=s.grid[y][x]-1;Bd&q=s.b[j];
  if(q.t==BROCA||q.t==TERMINAL||(q.t==ESTEIRA&&q.dir==(d+2)%4))continue;
  if(give(sn,j,r))return true;}
 return false;}

void tick(int sn,float dt){
 Sec&s=w.s[sn];
 for(int k=0;k<NB;k++){Bd&b=s.b[k];
  if(b.t==BROCA){b.cd+=dt;if(b.cd>2.5f&&eject(sn,k,b.item-1))b.cd=0;}
  else if(b.t==ESTEIRA&&b.item){b.tm+=dt*1.2f;if(b.tm>=1){int x=b.x+DX[b.dir],y=b.y+DY[b.dir];
     if(x>=0&&y>=0&&x<W&&y<H&&s.grid[y][x]&&give(sn,s.grid[y][x]-1,b.item-1))b.item=0;else b.tm=1;}}
  else if(b.t==REATOR&&b.ok){
   if(b.cd>0){b.cd-=dt;if(b.cd<=0)b.item=1;}
   else if(!b.item&&b.in[CU]>=3&&b.in[P]>=1){b.in[CU]-=3;b.in[P]--;b.cd=b.tm;}
   if(b.item&&eject(sn,k,CU3P))b.item=0;}
  else if(b.t==TERMINAL&&w.link[b.link]){b.cd+=dt;if(b.cd>1){b.cd=0;
    for(int r=0;r<NR;r++)if(b.in[r]){if(eject(sn,k,r))b.in[r]--;else if(r==FE||r==CU3P){s.st[r]++;b.in[r]--;}}
    if(b.filt&&s.st[b.filt-1]>0&&give(sn,k,b.filt-1))s.st[b.filt-1]--;}}
  else if(b.t==TORRE){b.cd-=dt;if(b.cd<=0&&b.in[FE]>0){float x=(b.x+1)*T,y=(b.y+1)*T;
    for(En&e:s.e)if(e.hp>0&&std::hypot(e.x-x,e.y-y)<7*T){e.hp-=10;b.cd=.6f;b.in[FE]--;b.dir=int(std::atan2(e.y-y,e.x-x)*100);b.tm=.1f;if(sn==w.cur)tiroT=.06f;break;}}
    b.tm-=dt;}
 }
 s.fcd-=dt;
 if(s.fila&&s.fcd<=0)for(En&e:s.e)if(e.hp<=0){int d=rand()%4;e.x=(d==0?0:d==1?W-1:rand()%W)*T+16;e.y=(d==2?0:d==3?H-1:rand()%H)*T+16;e.hp=40;s.fila--;s.fcd=.8f;break;}
 for(En&e:s.e)if(e.hp>0){float ax=23.5f*T-e.x,ay=15.5f*T-e.y,l=std::hypot(ax,ay)+.1f,v=28*dt;
  float nx=e.x+ax/l*v,ny=e.y+ay/l*v;int cx=(nx+ax/l*10)/T,cy=(ny+ay/l*10)/T,j=s.grid[cy][cx]-1;
  if(j>=0&&s.b[j].t!=ESTEIRA&&s.b[j].t!=TERMINAL){Bd&b=s.b[j];b.hp-=7*dt;
   if(b.hp<=0){if(b.t==NUCLEO){b.hp=900;for(int&q:s.st)q/=2;for(En&z:s.e)z.hp=0;s.fila=0;aviso(string("Core breached in ")+SN[sn]+": half the stock lost");}else del(s,j);}}
  else{e.x=nx;e.y=ny;}
  if(sn==w.cur&&std::hypot(e.x-s.sx,e.y-s.sy)<5*T){e.hp-=14*dt;tiroT=.05f;}}
}

// ---------- reator estilo SpaceChem ----------
struct At{int x,y,el,m;}at[64];int na;
struct Wd{int x,y,dx,dy,hold;}wd[2];
int ciclos,feitos,nm,camada=0,pincel=INI,seta=0;bool rodando=false;float passoT;
void reset(){na=0;ciclos=feitos=0;nm=1;rodando=false;for(int k=0;k<2;k++)wd[k]={1,k?6:1,1,0,0};}
void iniciar(Bd&b){reset();for(int k=0;k<2;k++)for(int c=0;c<80;c++)if(b.pc[k][c]==INI)wd[k]={c%GW,c/GW,DX[b.pd[k][c]-1],DY[b.pd[k][c]-1],0};rodando=true;}
int atomo(int x,int y){for(int i=0;i<na;i++)if(at[i].x==x&&at[i].y==y)return i;return -1;}
void falha(const char*s){rodando=false;aviso(s);}
bool bonder(const At&a){return (a.x==4||a.x==5)&&(a.y==3||a.y==4);}
void passo(Bd&b){
 ciclos++;bool sinc[2];for(int k=0;k<2;k++)sinc[k]=b.pc[k][wd[k].y*GW+wd[k].x]==SINC;
 for(int k=0;k<2&&rodando;k++){Wd&a=wd[k];int c=a.y*GW+a.x,d=b.pd[k][c],o=b.pc[k][c];
  if(d){a.dx=DX[d-1];a.dy=DY[d-1];}
  if(o==INA||o==INB){int y=o==INA?1:5;if(atomo(1,y)>=0||na>=60)return falha("Collision at input");at[na++]={1,y,o==INA?CU:P,nm++};}
  if(o==PEGA&&!a.hold){int i=atomo(a.x,a.y);if(i>=0)a.hold=at[i].m;}
  if(o==SOLTA)a.hold=0;
  if(o==LIGA)for(int i=0;i<na;i++)for(int j=0;j<na;j++)if(bonder(at[i])&&bonder(at[j])&&abs(at[i].x-at[j].x)+abs(at[i].y-at[j].y)==1&&at[i].m!=at[j].m){
     int de=at[j].m,para=at[i].m;for(int q=0;q<na;q++)if(at[q].m==de)at[q].m=para;for(Wd&z:wd)if(z.hold==de)z.hold=para;}
  if(o==SAI)for(int i=0;i<na;i++){int m=at[i].m,cu=0,p=0;bool ok=m!=wd[0].hold&&m!=wd[1].hold;
    for(int q=0;q<na;q++)if(at[q].m==m){ok&=at[q].x>=6;at[q].el==CU?cu++:p++;}
    if(ok&&cu==3&&p==1){int n=0;for(int q=0;q<na;q++)if(at[q].m!=m)at[n++]=at[q];na=n;feitos++;break;}}
  if(o==SINC&&!sinc[1-k])continue;
  int nx=a.x+a.dx,ny=a.y+a.dy;if(nx<0||ny<0||nx>=GW||ny>=GH)continue;
  if(a.hold){for(int i=0;i<na;i++)if(at[i].m==a.hold){int x=at[i].x+a.dx,y=at[i].y+a.dy,j=atomo(x,y);
      if(x<0||y<0||x>=GW||y>=GH||(j>=0&&at[j].m!=a.hold))return falha("Molecule collided");}
    for(int i=0;i<na;i++)if(at[i].m==a.hold){at[i].x+=a.dx;at[i].y+=a.dy;}}
  a.x=nx;a.y=ny;}
 if(feitos>=2){rodando=false;b.ok=1;b.tm=ciclos*.12f;aviso("Reactor ONLINE: "+std::to_string(ciclos/2)+" cycles per Cu3P");}
 else if(ciclos>600)falha("The program does not produce in a loop");}

void telaReator(float dt){
 Bd&b=w.s[w.cur].b[rb];const int X=330,Y=90,C=64;
 box(0,0,1280,720,0x11191cff);for(int i=0;i<1280;i+=32)line(i,0,i,720,0x1d2a2dff);
 panel(20,20,1240,56,0x3a1c18ff);text("REACTOR  |  goal: 3 Cu + 1 P bonded -> Cu3P",40,34,0xffd23fff,FG);
 panel(X-12,Y-12,GW*C+24,GH*C+24,0x394446ff);
 for(int y=0;y<GH;y++)for(int x=0;x<GW;x++){float px=X+x*C,py=Y+y*C;
  box(px+1,py+1,C-2,C-2,x<4?(y<4?0x24483cff:0x23394cff):x>=6?0x4a3626ff:0x2b3234ff);
  if((x==4||x==5)&&(y==3||y==4)){disc(px+32,py+32,24,0x8a8f86ff);disc(px+32,py+32,19,0x2b3234ff);text("+",px+26,py+20,0xd8d0b8ff,FG);}}
 text("INPUT α (Cu)",X+6,Y+4);text("INPUT ß (P)",X+6,Y+4*C+4);text("OUTPUT Ω",X+6*C+6,Y+4);
 for(int k=0;k<2;k++)for(int c=0;c<80;c++){Uint32 col=k?0x4aa8ffff:0xff5a45ff;float px=X+c%GW*C+(k?33:3),py=Y+c/GW*C+(k?38:20);
  const char*n[]={"","IN>","IN α","IN ß","GRAB","DROP","BOND","SYNC","OUT"};const char*s[]={"","→","↓","←","↑"};
  if(b.pd[k][c])text(s[b.pd[k][c]],px+8,py-4,col,FG);
  if(b.pc[k][c]){box(px,py+14,29,11,col&0xffffff55);text(n[b.pc[k][c]],px,py+9,0xffffffff);}}
 for(int i=0;i<na;i++)for(int j=0;j<na;j++)if(at[i].m==at[j].m&&abs(at[i].x-at[j].x)+abs(at[i].y-at[j].y)==1)
  for(int o=-3;o<=3;o++)line(X+at[i].x*C+32+o,Y+at[i].y*C+32+o,X+at[j].x*C+32+o,Y+at[j].y*C+32+o,0xeeeeeeff);
 for(int i=0;i<na;i++){float px=X+at[i].x*C+32,py=Y+at[i].y*C+32;disc(px,py,21,0x111111ff);disc(px,py,19,RC[at[i].el]);text(RN[at[i].el],px-9,py-9,0x101010ff);}
 for(int k=0;k<2;k++){Wd&a=wd[k];float px=X+a.x*C,py=Y+a.y*C;Uint32 col=k?0x4aa8ffff:0xff5a45ff;int g=a.hold?8:2;
  for(int q=0;q<2;q++){float cx=px+(q?C-g-14:g),cy=py+g;box(cx,cy,14,4,col);box(cx+(q?10:0),cy,4,14,col);cy=py+C-g-4;box(cx,cy,14,4,col);box(cx+(q?10:0),cy-10,4,14,col);}}
 if(btn(30,90,130,38,"RED WALDO",!camada))camada=0;
 if(btn(165,90,130,38,"BLUE WALDO",camada))camada=1;
 const char*pn[]={"ERASE","START","IN α","IN ß","GRAB","DROP","BOND","SYNC","OUTPUT"};
 for(int i=0;i<9;i++)if(btn(30,140+i*42,130,38,pn[i],pincel==i&&!seta))pincel=i,seta=0;
 const char*sn[]={"→ (D)","↓ (S)","← (A)","↑ (W)"};
 for(int i=0;i<4;i++)if(btn(165,140+i*42,130,38,sn[i],seta==i+1))seta=i+1;
 if(clk&&mx>=X&&my>=Y&&mx<X+GW*C&&my<Y+GH*C){int c=(my-Y)/C*GW+(mx-X)/C;
  if(pincel==INI&&!seta){for(int q=0;q<80;q++)if(b.pc[camada][q]==INI)b.pc[camada][q]=0;b.pc[camada][c]=INI;if(!b.pd[camada][c])b.pd[camada][c]=1;}
  else if(seta)b.pd[camada][c]=seta;else{b.pc[camada][c]=pincel;if(!pincel)b.pd[camada][c]=0;}
  b.ok=0;reset();clk=false;}
 panel(1000,90,260,330);
 const char*h[]={"Each waldo moves on its own","from START and follows","the arrows it steps on.","GRAB/DROP move the molecule.","BOND joins adjacent atoms","on the four '+' cells.","SYNC waits for the other one.","OUTPUT delivers a molecule","fully inside the brown area.","Make 2 products to validate."};
 for(int i=0;i<10;i++)text(h[i],1014,104+i*29);
 text("Cycles "+std::to_string(ciclos)+"   Output "+std::to_string(feitos)+"/2",1010,440,0x4fd0a0ff);
 if(btn(1000,480,260,48,"► RUN")){b.ok=0;iniciar(b);}
 if(btn(1000,535,260,48,"■ STOP"))reset();
 if(btn(1000,590,260,48,"BACK (Esc)"))tela=1,reset();
 if(rodando&&(passoT+=dt)>.22f){passoT=0;passo(b);}}

// ---------- mundo ----------
string arq(int n){char*p=SDL_GetPrefPath("linhadecinzas","jogo");string s=string(p)+"save"+std::to_string(n)+".dat";SDL_free(p);return s;}
void salvar(){FILE*f=fopen(arq(slot).c_str(),"wb");if(f){fwrite(&w,sizeof w,1,f);fclose(f);aviso("Game saved");}}
bool carregar(int n){FILE*f=fopen(arq(n).c_str(),"rb");if(!f)return false;bool ok=fread(&w,sizeof w,1,f)==1;fclose(f);return ok;}
float sX(float x){return (x-camx)*zoom+640;} float sY(float y){return (y-camy)*zoom+360;}

void desenhaBd(const Bd&b,int sn){
 float x=sX(b.x*T),y=sY(b.y*T),s=SZ[b.t]*T*zoom,u=s/32;
 if(b.t==ESTEIRA){box(x,y,s,s,0x151718ff);float o=std::fmod(tempo*1.2f,.25f)*4;
  for(int i=0;i<4;i++){float q=(i+o)*8*u;int d=b.dir;float px=d==0?q:d==2?s-q:4*u,py=d==1?q:d==3?s-q:4*u;box(x+px,y+py,d%2?24*u:2*u,d%2?2*u:24*u,0x4a5054ff);}
  if(b.item){float p=(b.tm-.5f)*s;disc(x+s/2+DX[b.dir]*p,y+s/2+DY[b.dir]*p,7*u,RC[b.item-1]);}return;}
 box(x+3*u,y+4*u,s,s,0x00000088);box(x,y,s,s,0x15171aff);box(x+u,y+u,s-2*u,s-2*u,0x7b7a6cff);box(x+2*u,y+2*u,s-3*u,s-3*u,0x4b4d45ff);
 for(int i=0;i<8;i++)box(x+2*u+i*3.5f*u,y+s-4*u,2*u,3*u,i%2?0x111111ff:0xc9a030ff);
 float c=x+s/2,m=y+s/2;
 if(b.t==BROCA){disc(c,m,11*u,0x1b1d1fff);for(int i=0;i<3;i++){float a=tempo*3+i*2.09f;for(int o=-1;o<2;o++)line(c+o,m,c+std::cos(a)*10*u+o,m+std::sin(a)*10*u,0xc4ccceff);}disc(c,m,3*u,RC[b.item-1]);}
 if(b.t==TORRE){disc(c,m,10*u,0x7a1f18ff);float a=b.dir/100.f;for(int o=-2;o<=2;o++)line(c,m+o,c+std::cos(a)*16*u,m+std::sin(a)*16*u+o,b.tm>0?0xffe080ff:0x101010ff);disc(c,m,5*u,0x2a2e31ff);disc(x+5*u,y+5*u,2*u,b.in[FE]?0x57c440ff:0xff3b2fff);}
 if(b.t==REATOR){for(int i=0;i<4;i++){float px=x+(i%2?23:9)*u,py=y+(i/2?22:9)*u;disc(px,py,7*u,0x8a5a20ff);disc(px-u,py-u,4*u,0xd09038ff);}
  box(c-2*u,y+3*u,4*u,26*u,0xb52f27ff);disc(c,m,3*u,b.ok?0x57c440ff:0xffd23fff);if(b.cd>0)for(int i=0;i<3;i++)disc(x+9*u,y+(4-std::fmod(tempo*5+i*4,12))*u,(2+i)*u,0xc0bcb044);}
 if(b.t==NUCLEO){box(c-11*u,m-11*u,22*u,22*u,0x7a1f18ff);for(int i=0;i<5;i++){float a=-1.5708f+i*2.5133f,z=a+2.5133f;line(c+std::cos(a)*9*u,m+std::sin(a)*9*u,c+std::cos(z)*9*u,m+std::sin(z)*9*u,0xffd23fff);}}
 if(b.t==TERMINAL){box(x+4*u,y+8*u,24*u,16*u,0x2f4a5eff);text(b.filt?string("> ")+RN[b.filt-1]:"<>",x+4,y+s/2-9,0xffd23fff);}
 if(b.t==MURO)box(x+6*u,y+6*u,20*u,18*u,0x66645aff);}

void jogo(float dt){
 Sec&s=w.s[w.cur];const Uint8*k=SDL_GetKeyboardState(0);
 float vx=k[SDL_SCANCODE_D]-k[SDL_SCANCODE_A],vy=k[SDL_SCANCODE_S]-k[SDL_SCANCODE_W];
 auto anda=[&](float dx,float dy){int x=(s.sx+dx)/T,y=(s.sy+dy)/T;if(x<0||y<0||x>=W||y>=H)return;int j=s.grid[y][x]-1;if(j<0||s.b[j].t==ESTEIRA){s.sx+=dx;s.sy+=dy;}};
 anda(vx*70*dt,0);anda(0,vy*70*dt);
 float ax=k[SDL_SCANCODE_RIGHT]-k[SDL_SCANCODE_LEFT],ay=k[SDL_SCANCODE_DOWN]-k[SDL_SCANCODE_UP];
 if(ax||ay){livre=true;camx+=ax*500*dt/zoom;camy+=ay*500*dt/zoom;}
 if(!livre){camx=s.sx;camy=s.sy;}
 box(0,0,1280,720,0x0c0d0cff);
 for(int y=0;y<H;y++)for(int x=0;x<W;x++){float px=sX(x*T),py=sY(y*T),z=T*zoom;if(px<-z||py<-z||px>1280||py>720)continue;
  int h=(x*73+y*151+w.cur*37)%11;Uint32 base[]={0x32383aff,0x343826ff,0x42321fff};box(px,py,z+1,z+1,base[w.cur]);
  box(px+h*2*zoom,py+(h*5%27)*zoom,4*zoom,2*zoom,0x00000050);
  if(s.ore[y][x])for(int i=0;i<3;i++)disc(px+(7+(h*3+i*11)%20)*zoom,py+(7+(h*7+i*9)%20)*zoom,4*zoom,RC[s.ore[y][x]-1]);}
 auto rev=[&](int cx,int cy,int r){for(int y=std::max(0,cy-r);y<std::min(H,cy+r);y++)for(int x=std::max(0,cx-r);x<std::min(W,cx+r);x++)if((x-cx)*(x-cx)+(y-cy)*(y-cy)<r*r)s.seen[y][x]=1;};
 rev(s.sx/T,s.sy/T,8);
 for(Bd&b:s.b)if(b.t){rev(b.x+1,b.y+1,b.t==NUCLEO?11:4);desenhaBd(b,w.cur);}
 for(En&e:s.e)if(e.hp>0){float x=sX(e.x),y=sY(e.y);for(int i=-1;i<2;i++){float p=std::sin(tempo*8+i)*4;line(x-13*zoom,y+(i*7+p)*zoom,x+13*zoom,y+(i*7-p)*zoom,0x160907ff);}disc(x,y,9*zoom,0x73291fff);disc(x,y,3*zoom,0xff7a2eff);
   if(tiroT>0&&std::hypot(e.x-s.sx,e.y-s.sy)<5*T)line(sX(s.sx),sY(s.sy),x,y,0xffe080ff);}
 {float x=sX(s.sx),y=sY(s.sy);disc(x+3,y+4,10*zoom,0x00000077);disc(x,y,9*zoom,0xa3312aff);disc(x,y,5*zoom,0x3d4a35ff);box(x,y-2*zoom,15*zoom,3*zoom,0x0a0a0aff);}
 for(int y=0;y<H;y++)for(int x=0;x<W;x++)if(!s.seen[y][x])box(sX(x*T),sY(y*T),T*zoom+1,T*zoom+1,0x171c1ea8);
 if(zoom<.8f){Uint32 a=Uint32((.8f-zoom)*70);for(int i=0;i<9;i++){float x=std::fmod(i*211+tempo*(14+i),1600.f)-160,y=(i*137)%720;for(int j=0;j<5;j++)disc(x+j*42,y+(j%2)*22,55+(j*13)%30,0xb4b0a400|a);}}
 int tx=std::floor(((mx-640)/zoom+camx)/T),ty=std::floor(((my-360)/zoom+camy)/T);
 bool campo=my>50&&my<600&&tx>=0&&ty>=0&&tx<W&&ty<H;
 Uint32 bt=SDL_GetMouseState(0,0);static int lx=-1,ly=-1;
 if(!(bt&SDL_BUTTON_LMASK))lx=-1;
 if(tool&&campo){int n=SZ[tool];box(sX(tx*T),sY(ty*T),n*T*zoom,n*T*zoom,livreArea(s,tx,ty,n)?0x50d05055:0xe0402055);
  if((bt&SDL_BUTTON_LMASK)&&(clk||(lx>=0&&(tool==ESTEIRA||tool==MURO)&&(tx!=lx||ty!=ly)))){
   if(tool==ESTEIRA&&lx>=0){rot=tx>lx?0:ty>ly?1:tx<lx?2:3;int j=s.grid[ly][lx]-1;if(j>=0&&s.b[j].t==ESTEIRA)s.b[j].dir=rot;}
   if(put(s,tool,tx,ty,rot)>=0)sfx=.1f;lx=tx;ly=ty;}}
 if(campo&&(bt&SDL_BUTTON_RMASK)){int j=s.grid[ty][tx]-1;if(j>=0&&s.b[j].t!=NUCLEO&&s.b[j].t!=TERMINAL){s.st[FE]+=CUSTO[s.b[j].t]/2;del(s,j);}}
 static Uint32 ult=0;
 if(!tool&&campo&&clk){int j=s.grid[ty][tx]-1;bool dbl=SDL_GetTicks()-ult<400;ult=SDL_GetTicks();
  if(j>=0&&dbl){if(s.b[j].t==REATOR){rb=j;tela=3;reset();}if(s.b[j].t==TERMINAL){s.b[j].filt=(s.b[j].filt+1)%(NR+1);aviso(s.b[j].filt?string("Terminal exports from storage: ")+RN[s.b[j].filt-1]:"Terminal: only what arrives by conveyor");ult=0;}}}
 panel(0,0,1280,48);text(SN[w.cur],16,14,0xffd23fff);
 for(int r=0;r<NR;r++){disc(330+r*130,24,8,RC[r]);text(string(RN[r])+" "+std::to_string(s.st[r]),345+r*130,14);}
 text("Incoming invaders: "+std::to_string(s.fila),900,14,s.fila?0xff5a45ff:0x808878ff);
 panel(0,640,1280,80);
 if(btn(10,652,110,54,"Cursor",!tool))tool=0;
 for(int i=BROCA;i<=REATOR;i++)if(btn(10+i*116,652,110,54,string(NOME[i])+" "+std::to_string(CUSTO[i]),tool==i))tool=i;
 if(btn(760,652,160,54,"CALL WAVE"))s.fila+=8,aviso("Wave summoned");
 if(btn(930,652,110,54,"MAP (M)"))tela=2;
 if(btn(1050,652,100,54,"Save"))salvar();
 if(btn(1160,652,110,54,"Menu"))salvar(),tela=0;
 panel(10,602,860,34);text(DICA[tool],22,609);
 text("WASD move | arrows cam | F follow | wheel zoom | R turn",885,609);}

void mapa(){
 box(0,0,1280,720,0x17262aff);for(int i=0;i<1280;i+=40){line(i,0,i,720,0x26393dff);line(0,i,1280,i,0x26393dff);}
 text("INDUSTRIAL UNION MAP",40,24,0xffd23fff,FG);
 const int px[]={130,130,700},py[]={90,390,240};
 for(int l=0;l<3;l++){float a=px[LK[l][0]]+210,b=py[LK[l][0]]+120,c=px[LK[l][1]]+210,d=py[LK[l][1]]+120;for(int o=-4;o<=4;o++)line(a+o,b,c+o,d,w.link[l]?0xc9a030ff:0x555a58ff);}
 for(int n=0;n<3;n++){Sec&s=w.s[n];panel(px[n],py[n],420,240,n==w.cur?0x4a2a22ff:n==2?0x42321fff:0x2f3a32ff);
  text(SN[n],px[n]+20,py[n]+16,0xffd23fff,FG);
  for(int r=0;r<NR;r++){disc(px[n]+30,py[n]+72+r*28,8,RC[r]);text(string(RN[r])+": "+std::to_string(s.st[r]),px[n]+50,py[n]+62+r*28);}
  int q=0;for(Bd&b:s.b)q+=b.t&&b.t!=NUCLEO;text(std::to_string(q)+" buildings",px[n]+220,py[n]+70);
  if(btn(px[n]+220,py[n]+170,180,48,n==w.cur?"RETURN HERE":"TRAVEL"))w.cur=n,tela=1,livre=false,tool=0;}
 const int bx[]={560,560,40},byy[]={180,500,335};
 const int ex[3][2][2]={{{46,15},{0,8}},{{46,15},{0,22}},{{23,30},{23,0}}};
 for(int l=0;l<3;l++){if(w.link[l])continue;
  if(btn(bx[l],byy[l],l==2?250:220,46,"Frontier: 40 Fe")){Sec&a=w.s[w.cur];
   if(a.st[FE]<40){aviso("You need 40 Fe in this sector");continue;}
   a.st[FE]-=40;w.link[l]=1;
   for(int e=0;e<2;e++){Sec&s=w.s[LK[l][e]];int x=ex[l][e][0],y=ex[l][e][1];
    for(int j=y;j<y+2;j++)for(int i=x;i<x+2;i++)if(s.grid[j][i])del(s,s.grid[j][i]-1);
    int t=put(s,TERMINAL,x,y,0);if(t>=0){s.b[t].link=l;s.seen[y][x]=1;}}
   aviso("Terminals built at the edges of both sectors");}}
 text("Convey items to the border terminal, or double-click it to export from storage.",40,660);}

// ---------- som: marcha original sintetizada ----------
void audio(void*,Uint8*out,int len){
 static double t=0,f1=0,f2=0;static unsigned rnd=1;
 const int mel[]={57,57,60,64,62,60,59,56,57,0,64,65,64,62,60,59,57,57,60,64,69,67,65,64,62,65,64,60,59,56,57,0};
 float*o=(float*)out;
 for(int i=0;i<len/4;i++){t+=1./44100;int p=int(t*3.4);double q=std::fmod(t*3.4,1.);rnd=rnd*1103515245+12345;float n=(rnd>>16&1023)/512.f-1,v=0;
  if(musica){int m=mel[p%32];f1+=m?440*std::pow(2,(m-69)/12.)/44100:0;f2+=(p%4<2?55:82.4)/44100;
   if(m)v+=(std::fmod(f1,1.)<.5?.04f:-.04f)*(1-q*.6);v+=(std::fabs(std::fmod(f2,1.)-.5)-.25)*.3f*(1-q);if(p%2)v+=n*.05f*std::exp(-q*14);}
  v+=n*sfx*.3f;sfx*=.9993f;if(tiroT>0)v+=n*.06f;o[i]=v;}}

int main(){
 SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO);TTF_Init();
 SDL_Window*win=SDL_CreateWindow("GVxE",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,1280,720,SDL_WINDOW_RESIZABLE);
 R=SDL_CreateRenderer(win,-1,SDL_RENDERER_ACCELERATED|SDL_RENDERER_PRESENTVSYNC);
 SDL_RenderSetLogicalSize(R,1280,720);SDL_SetRenderDrawBlendMode(R,SDL_BLENDMODE_BLEND);
 char*base=SDL_GetBasePath();string fp=string(base?base:"")+"Mx437_DOS-V_TWN16.ttf";SDL_free(base);
 F=TTF_OpenFont(fp.c_str(),16);FG=TTF_OpenFont(fp.c_str(),32);
 if(!F||!FG){fprintf(stderr,"Font not found: %s\n",fp.c_str());return 1;}
 SDL_AudioSpec a{};a.freq=44100;a.format=AUDIO_F32SYS;a.channels=1;a.samples=1024;a.callback=audio;
 SDL_AudioDeviceID dev=SDL_OpenAudioDevice(0,0,&a,0,0);SDL_PauseAudioDevice(dev,0);
 Uint32 antes=SDL_GetTicks();bool sair=false;
 while(!sair){clk=false;SDL_Event e;
  while(SDL_PollEvent(&e)){
   if(e.type==SDL_QUIT){sair=true;if(tela)salvar();}
   if(e.type==SDL_MOUSEBUTTONDOWN&&e.button.button==1)clk=true,mx=e.button.x,my=e.button.y;
   if(e.type==SDL_MOUSEMOTION)mx=e.motion.x,my=e.motion.y;
   if(e.type==SDL_MOUSEWHEEL&&tela==1)zoom=std::clamp(zoom*(e.wheel.y>0?1.15f:.87f),.45f,2.2f);
   if(e.type==SDL_KEYDOWN){SDL_Keycode c=e.key.keysym.sym;
    if(c==SDLK_ESCAPE){if(tela==3)reset();if(tela==1&&tool)tool=0;else if(tela>1)tela=1;else if(tela==1)salvar(),tela=0;}
    if(c==SDLK_m&&(tela==1||tela==2))tela=3-tela;
    if(c==SDLK_f)livre=false;if(c==SDLK_r)rot=(rot+1)%4;
    if(tela==3){if(c==SDLK_d)seta=1;if(c==SDLK_s)seta=2;if(c==SDLK_a)seta=3;if(c==SDLK_w)seta=4;if(c==SDLK_TAB)camada^=1;}}}
  Uint32 ag=SDL_GetTicks();float dt=std::min(.05f,(ag-antes)/1000.f);antes=ag;tempo+=dt;msgT-=dt;tiroT-=dt;
  if(tela){for(int n=0;n<3;n++)tick(n,dt);}
  if(tela==1)jogo(dt);else if(tela==2)mapa();else if(tela==3)telaReator(dt);
  else{box(0,0,1280,720,0x140c0bff);
   for(int i=0;i<7;i++){float x=80+i*190,h=150+(i*67)%130;box(x,720-h,70,h,0x241a18ff);for(int j=0;j<4;j++)disc(x+35+std::sin(tempo+j)*12,720-h-30-j*40,18+j*9,0x8a807024);}
   text("GVxE",608,90,0xff5a45ff,FG);text("the dance of the machines",540,135);
   for(int n=1;n<=3;n++){FILE*f=fopen(arq(n).c_str(),"rb");bool tem=f;if(f)fclose(f);float y=130+n*70;
    if(btn(440,y,280,56,(tem?"Continue save ":"New game ")+std::to_string(n))){slot=n;if(!carregar(n))novo();tela=1;livre=false;}
    if(tem&&btn(730,y,110,56,"Delete"))remove(arq(n).c_str());}
   if(btn(440,430,400,50,full?"Fullscreen: ON":"Fullscreen: OFF")){full=!full;SDL_SetWindowFullscreen(win,full?SDL_WINDOW_FULLSCREEN_DESKTOP:0);}
   if(btn(440,490,400,50,musica?"Music: ON":"Music: OFF"))musica=!musica;
   if(btn(440,550,400,50,"Quit"))sair=true;}
  if(msgT>0){panel(340,56,600,36,0x3a1c18ff);text(msg,356,65,0xffd23fff);}
  SDL_RenderPresent(R);}
 SDL_Quit();}
