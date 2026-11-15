#ifndef AWM_PERF_SCOPE_H
#define AWM_PERF_SCOPE_H
extern void awm_perf_enter(const char *) __attribute__((weak));
extern void awm_perf_leave(const char *) __attribute__((weak));
typedef struct { const char *name; } AwmPerfScope;
static inline void awm_perf_done(AwmPerfScope *scope) { if(awm_perf_leave)awm_perf_leave(scope->name); }
#define AWM_PERF_SCOPE(name) AwmPerfScope awm_scope __attribute__((cleanup(awm_perf_done)))={name}; if(awm_perf_enter)awm_perf_enter(name)
#endif
