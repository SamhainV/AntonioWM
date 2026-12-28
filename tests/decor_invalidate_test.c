#include "wm.h"
#include <assert.h>
#include <stdio.h>
WM wm;static Window seen[5];static size_t count;
int XClearArea(Display*d,Window w,int x,int y,unsigned int width,unsigned int height,Bool expose){(void)d;assert(x==0&&y==0&&width==0&&height==0&&expose==True);assert(count<5);seen[count++]=w;return 1;}
int main(void){Client c={0};c.frame=1;c.titlebar=2;c.button_minimize=3;c.button_maximize=4;c.button_close=5;c.decor=CLIENT_DECOR_FULL;decor_invalidate(&c);assert(count==5);for(size_t i=0;i<5;++i)assert(seen[i]==i+1);count=0;c.fullscreen=true;decor_invalidate(&c);assert(count==0);c.fullscreen=false;c.decor=CLIENT_DECOR_NONE;decor_invalidate(&c);assert(count==0);c.decor=CLIENT_DECOR_BORDER;c.titlebar=c.button_minimize=c.button_maximize=c.button_close=None;decor_invalidate(&c);assert(count==1&&seen[0]==1);puts("PASS explicit asynchronous decoration invalidation covers all drawables and preserves fullscreen/no-decor");return 0;}
