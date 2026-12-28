#ifdef calloc
#undef calloc
#endif
#include "wm.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
WM wm;
void reference_ewmh_update_client_list(void);
static Client clients[500];static Window children[504],mapping[500],stacked[500];static size_t child_count,mapping_count,stacked_count,queries,linear_calls,allocations,fail_at;static bool active;
void *fixture_calloc(size_t count,size_t size){++allocations;if(allocations==fail_at)return NULL;return calloc(count,size);}
bool x11_transaction_active(void){return active;}
Client *client_find_any(Window w){++linear_calls;for(Client*c=wm.clients;c;c=c->next)if(c->frame==w||c->window==w)return c;return NULL;}
Status XQueryTree(Display*d,Window w,Window*r,Window*p,Window**out,unsigned int*n){(void)d;(void)w;++queries;*r=1;*p=0;*n=(unsigned int)child_count;*out=malloc(child_count*sizeof(Window));assert(*out);memcpy(*out,children,child_count*sizeof(Window));return 1;}
int XChangeProperty(Display*d,Window w,Atom atom,Atom type,int format,int mode,const unsigned char*data,int n){(void)d;(void)w;(void)type;(void)format;(void)mode;if(atom==101){mapping_count=(size_t)n;memcpy(mapping,data,(size_t)n*sizeof(Window));}if(atom==102){stacked_count=(size_t)n;memcpy(stacked,data,(size_t)n*sizeof(Window));}return 1;}
int XDeleteProperty(Display*d,Window w,Atom a){(void)d;(void)w;if(a==101)mapping_count=0;if(a==102)stacked_count=0;return 1;}
int XFree(void*p){free(p);return 1;}
int main(void)
{
 const size_t counts[]={0,1,50,100,200,500};unsigned int seed=20261227U;
 for(size_t c=0;c<6;++c){size_t n=counts[c];memset(&wm,0,sizeof(wm));wm.root=1;wm.atoms.net_client_list=101;wm.atoms.net_client_list_stacking=102;wm.clients=n?clients:NULL;child_count=0;
  for(size_t i=0;i<n;++i){memset(&clients[i],0,sizeof(Client));clients[i].window=10000+i;clients[i].frame=1000+i;clients[i].visible=i%3!=0;clients[i].next=i+1<n?&clients[i+1]:NULL;children[child_count++]=clients[i].frame;}
  children[child_count++]=6000;children[child_count++]=10000;for(size_t i=child_count-1;i>0;--i){seed=seed*1664525U+1013904223U;size_t j=seed%(i+1);Window t=children[i];children[i]=children[j];children[j]=t;}
  allocations=fail_at=0;active=false;reference_ewmh_update_client_list();Window expected_mapping[500],expected_stacking[500];size_t nm=mapping_count,ns=stacked_count;memcpy(expected_mapping,mapping,nm*sizeof(Window));memcpy(expected_stacking,stacked,ns*sizeof(Window));
  allocations=queries=linear_calls=0;active=true;for(int i=0;i<500;++i)ewmh_update_client_list();assert(queries==0);ewmh_flush_client_list();assert(queries==(n?1U:0U)&&linear_calls==0);assert(mapping_count==nm&&stacked_count==ns);assert(!memcmp(mapping,expected_mapping,nm*sizeof(Window))&&!memcmp(stacked,expected_stacking,ns*sizeof(Window)));ewmh_flush_client_list();assert(queries==(n?1U:0U));
  if(n){allocations=0;fail_at=3;linear_calls=0;ewmh_update_client_list();ewmh_flush_client_list();assert(linear_calls>0&&mapping_count==nm&&stacked_count==ns&&!memcmp(stacked,expected_stacking,ns*sizeof(Window)));fail_at=0;}
  printf("PASS EWMH n=%zu: mapping order, actual tree/unmapped frames, one final query and allocation fallback\n",n);
 }
 return 0;
}
