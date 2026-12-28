#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static uint64_t now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000000ULL+(uint64_t)t.tv_nsec;}
int main(int argc,char **argv){assert(argc==3);Display*d=XOpenDisplay(NULL);assert(d);FILE*f=fopen(argv[1],"wx");assert(f);int duration=atoi(argv[2]);uint64_t until=now()+(uint64_t)duration*1000000000ULL;fputs("sequence,type,send_ns\n",f);
 for(unsigned int i=0;now()<until;++i){XEvent e={0};int type=i%2==0?KeyPress:MotionNotify;e.type=type;
  if(type==KeyPress){e.xkey.window=DefaultRootWindow(d);e.xkey.root=e.xkey.window;e.xkey.state=0x4157;e.xkey.x=(int)i;e.xkey.keycode=255;}
  else{e.xmotion.window=DefaultRootWindow(d);e.xmotion.root=e.xmotion.window;e.xmotion.state=0x4157;e.xmotion.x=(int)i;}
  uint64_t sent=now();assert(XSendEvent(d,DefaultRootWindow(d),False,SubstructureNotifyMask,&e));XFlush(d);fprintf(f,"%u,%d,%llu\n",i,type,(unsigned long long)sent);fflush(f);struct timespec pause={0,50000000};nanosleep(&pause,NULL);
 }
 XCloseDisplay(d);fclose(f);return 0;}
