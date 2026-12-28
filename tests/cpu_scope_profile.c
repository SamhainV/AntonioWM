#define _POSIX_C_SOURCE 200809L
#include "cpu_scope_profile.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#define LIMIT 500000U
static struct {const char *name;uint64_t start,end,cpu,exclusive;} records[LIMIT];
static size_t used;static AwmCpuScope *current;
static uint64_t ns(clockid_t id){struct timespec t;clock_gettime(id,&t);return (uint64_t)t.tv_sec*1000000000ULL+(uint64_t)t.tv_nsec;}
void awm_cpu_scope_enter(AwmCpuScope *scope,const char *name){scope->name=name;scope->parent=current;current=scope;scope->start_wall=ns(CLOCK_MONOTONIC);scope->start_cpu=ns(CLOCK_THREAD_CPUTIME_ID);}
void awm_cpu_scope_leave(AwmCpuScope *scope){uint64_t cpu=ns(CLOCK_THREAD_CPUTIME_ID)-scope->start_cpu,end=ns(CLOCK_MONOTONIC);current=scope->parent;if(current)current->children_cpu+=cpu;if(used==LIMIT)abort();records[used].name=scope->name;records[used].start=scope->start_wall;records[used].end=end;records[used].cpu=cpu;records[used].exclusive=cpu>=scope->children_cpu?cpu-scope->children_cpu:0;++used;}
__attribute__((destructor)) static void dump(void){const char *p=getenv("AWM_SCOPE_OUTPUT");if(!p)return;FILE *f=fopen(p,"wx");if(!f)abort();fputs("function,start_ns,end_ns,cpu_ns,exclusive_cpu_ns\n",f);for(size_t i=0;i<used;++i)fprintf(f,"%s,%llu,%llu,%llu,%llu\n",records[i].name,(unsigned long long)records[i].start,(unsigned long long)records[i].end,(unsigned long long)records[i].cpu,(unsigned long long)records[i].exclusive);fclose(f);}
