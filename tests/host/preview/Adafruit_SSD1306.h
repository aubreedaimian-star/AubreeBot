#pragma once
// Preview-only 128x64 framebuffer implementing the subset of Adafruit_GFX that display.cpp uses.
#include "Wire.h"
#include <cstdlib>
#include <cstring>
#define SSD1306_WHITE 1
#define SSD1306_BLACK 0
#define SSD1306_SWITCHCAPVCC 2
extern uint8_t g_page[1024];   // SSD1306 native page-order buffer (same layout as the real library)
extern int g_displayCalls;
class Adafruit_SSD1306 { public:
  Adafruit_SSD1306(int,int,TwoWire*,int){} bool begin(int,uint8_t,bool,bool){return true;}
  void px(int x,int y,int c){ if(x>=0&&x<128&&y>=0&&y<64){ if(c) g_page[x+(y/8)*128]|=(1<<(y&7)); else g_page[x+(y/8)*128]&=~(1<<(y&7)); } }
  uint8_t* getBuffer(){ return g_page; }
  void drawPixel(int x,int y,int c){ px(x,y,c);} void clearDisplay(){ memset(g_page,0,sizeof g_page);} void display(){ g_displayCalls++; }
  void fillRect(int x,int y,int w,int h,int c){ for(int j=0;j<h;j++)for(int i=0;i<w;i++)px(x+i,y+j,c);}
  void drawRect(int x,int y,int w,int h,int c){ for(int i=0;i<w;i++){px(x+i,y,c);px(x+i,y+h-1,c);} for(int j=0;j<h;j++){px(x,y+j,c);px(x+w-1,y+j,c);} }
  void fillCircle(int cx,int cy,int r,int c){ for(int j=-r;j<=r;j++)for(int i=-r;i<=r;i++) if(i*i+j*j<=r*r) px(cx+i,cy+j,c);}
  void drawCircle(int cx,int cy,int r,int c){ for(int j=-r;j<=r;j++)for(int i=-r;i<=r;i++){int d=i*i+j*j; if(d<=r*r && d>(r-1)*(r-1)) px(cx+i,cy+j,c);} }
  void fillTriangle(int x0,int y0,int x1,int y1,int x2,int y2,int c){
    int minx=std::min(x0,std::min(x1,x2)),maxx=std::max(x0,std::max(x1,x2)),miny=std::min(y0,std::min(y1,y2)),maxy=std::max(y0,std::max(y1,y2));
    auto e=[&](int ax,int ay,int bx,int by,int X,int Y){return (long)(bx-ax)*(Y-ay)-(long)(by-ay)*(X-ax);};
    for(int y=miny;y<=maxy;y++)for(int x=minx;x<=maxx;x++){long a=e(x0,y0,x1,y1,x,y),b=e(x1,y1,x2,y2,x,y),d=e(x2,y2,x0,y0,x,y); if((a>=0&&b>=0&&d>=0)||(a<=0&&b<=0&&d<=0))px(x,y,c);} }
  void drawLine(int x0,int y0,int x1,int y1,int c){ int dx=abs(x1-x0),sx=x0<x1?1:-1,dy=-abs(y1-y0),sy=y0<y1?1:-1,err=dx+dy; for(;;){px(x0,y0,c); if(x0==x1&&y0==y1)break; int e2=2*err; if(e2>=dy){err+=dy;x0+=sx;} if(e2<=dx){err+=dx;y0+=sy;}} }
  void fillRoundRect(int x,int y,int w,int h,int r,int c){ for(int j=0;j<h;j++)for(int i=0;i<w;i++){ int cx=i<r?r-1-i:(i>=w-r?i-(w-r):-1), cy=j<r?r-1-j:(j>=h-r?j-(h-r):-1); if(cx>=0&&cy>=0&&cx*cx+cy*cy>(r-1)*(r-1)+r) continue; px(x+i,y+j,c);} }
  void setTextColor(int){} void setTextSize(int){} void setCursor(int,int){} void print(const char*){} };
