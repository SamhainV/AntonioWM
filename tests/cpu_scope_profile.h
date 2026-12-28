#ifndef AWM_CPU_SCOPE_PROFILE_H
#define AWM_CPU_SCOPE_PROFILE_H
#include <stdint.h>
typedef struct AwmCpuScope { const char *name;uint64_t start_wall,start_cpu,children_cpu;struct AwmCpuScope *parent; } AwmCpuScope;
extern void awm_cpu_scope_enter(AwmCpuScope *,const char *) __attribute__((weak));
extern void awm_cpu_scope_leave(AwmCpuScope *) __attribute__((weak));
static inline void awm_cpu_scope_done(AwmCpuScope *scope){if(awm_cpu_scope_leave)awm_cpu_scope_leave(scope);}
#define AWM_CPU_SCOPE(name) AwmCpuScope awm_cpu_scope __attribute__((cleanup(awm_cpu_scope_done)))={0};if(awm_cpu_scope_enter)awm_cpu_scope_enter(&awm_cpu_scope,name)
#endif
