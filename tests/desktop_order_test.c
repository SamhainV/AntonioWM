#include "wm.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
WM wm;static Client clients[5];static Window order[5]={103,101,104,100,102},seen[8];static size_t used;static bool query_ok=true;
Client *client_find(Window w){for(Client*c=wm.clients;c;c=c->next)if(c->window==w)return c;return NULL;}
bool client_is_focus_candidate(const Client*c){(void)c;return true;}
void client_set_visible(Client*c,bool visible){if(c->visible==visible)return;c->visible=visible;if(visible)seen[used++]=c->frame;}
void client_show_for_desktop(Client*c){client_set_visible(c,true);}
void switcher_cancel(void){}void task_preview_cancel(void){}void ewmh_recalculate_workarea(void){}void client_focus(Client*c,bool raise){(void)c;(void)raise;}void ewmh_update_client_list(void){}void stacking_enforce(void){}void taskbar_update(void){}
Status XQueryTree(Display*d,Window w,Window*r,Window*p,Window**children,unsigned int*n){(void)d;(void)w;if(!query_ok)return 0;*r=1;*p=0;*n=5;*children=malloc(sizeof(order));assert(*children);for(size_t i=0;i<5;++i)(*children)[i]=order[i];return 1;}
int XFree(void*p){free(p);return 1;}
static void reset(void){static Window focus[2];used=0;wm.root=1;wm.desktop_count=2;wm.current_desktop=0;wm.desktop_focus=focus;wm.clients=clients;wm.clients_tail=&clients[4];for(size_t i=0;i<5;++i){clients[i]=(Client){0};clients[i].window=200+i;clients[i].frame=100+i;clients[i].mapped=true;clients[i].desktop=1;clients[i].next=i<4?&clients[i+1]:NULL;clients[i].previous=i?&clients[i-1]:NULL;}}
int main(void){reset();desktop_switch(1);assert(used==5);for(size_t i=0;i<5;++i)assert(seen[i]==order[4-i]);reset();query_ok=false;desktop_switch(1);assert(used==5);for(size_t i=0;i<5;++i)assert(seen[i]==100+i);reset();query_ok=true;clients[2].minimized=true;clients[3].desktop=0;clients[4].desktop=0;clients[4].sticky=true;desktop_switch(1);assert(used==3&&seen[0]==100&&seen[1]==104&&seen[2]==101);puts("PASS top-to-bottom mapping, original-order fallback, minimized/sticky eligibility and unchanged stacking");return 0;}
