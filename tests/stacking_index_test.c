#include "wm.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
WM wm;
void reference_stacking_enforce(void);
static Client clients[500];static Window children[504],observed[504];static size_t child_count,observed_count,lookup_calls;static bool menu;
bool x11_transaction_active(void){return false;}
bool menu_is_open(void){return menu;}
void ewmh_update_client_list(void){}
void task_preview_raise(void){}
void switcher_raise(void){}
Client *client_find(Window window){for(Client *c=wm.clients;c;c=c->next)if(c->window==window)return c;return NULL;}
Client *client_find_any(Window window){++lookup_calls;for(Client *c=wm.clients;c;c=c->next)if(c->frame==window)return c;return NULL;}
Status XQueryTree(Display *d,Window w,Window *root,Window *parent,Window **out,unsigned int *n){(void)d;(void)w;*root=wm.root;*parent=None;*n=(unsigned int)child_count;*out=malloc(child_count*sizeof(Window));assert(*out);memcpy(*out,children,child_count*sizeof(Window));return 1;}
int XRestackWindows(Display *d,Window *windows,int n){(void)d;observed_count=(size_t)n;memcpy(observed,windows,observed_count*sizeof(Window));return 1;}
int XFree(void *p){free(p);return 0;}
int main(void)
{
 const size_t counts[]={2,50,100,200,500};unsigned int seed=20279293U;
 for(size_t size=0;size<sizeof(counts)/sizeof(counts[0]);++size)for(int variant=0;variant<4;++variant){
  size_t n=counts[size];memset(&wm,0,sizeof(wm));memset(clients,0,sizeof(clients));wm.root=1;wm.taskbar_window=8000;wm.menu_window=8001;menu=variant%2!=0;wm.clients=&clients[0];child_count=0;
  for(size_t i=0;i<n;++i){Client *c=&clients[i];c->window=10000+i;c->frame=5000+(i*137)%1009;c->visible=variant!=3||i%4!=0;c->window_type=CLIENT_TYPE_NORMAL;c->next=i+1<n?&clients[i+1]:NULL;
   if(variant){c->above=i%11==0;c->below=i%13==0;c->fullscreen=i%17==0;if(i>0&&i%7==0)c->transient_for=clients[i-1].window;if(i%19==0)c->window_type=CLIENT_TYPE_DOCK;}
   children[child_count++]=c->frame;
  }
  children[child_count++]=wm.taskbar_window;if(menu)children[child_count++]=wm.menu_window;children[child_count++]=9000;
  for(size_t i=child_count-1;i>0;--i){seed=seed*1664525U+1013904223U;size_t j=seed%(i+1);Window t=children[i];children[i]=children[j];children[j]=t;}
  observed_count=lookup_calls=0;reference_stacking_enforce();Window expected[504];size_t expected_count=observed_count;memcpy(expected,observed,expected_count*sizeof(Window));assert(lookup_calls>0);
  observed_count=lookup_calls=0;stacking_enforce();assert(observed_count==expected_count&&memcmp(expected,observed,expected_count*sizeof(Window))==0);assert(lookup_calls==0);
  printf("PASS stacking reference equivalence n=%zu variant=%d; no repeated frame lookup\n",n,variant);
 }
 return 0;
}
