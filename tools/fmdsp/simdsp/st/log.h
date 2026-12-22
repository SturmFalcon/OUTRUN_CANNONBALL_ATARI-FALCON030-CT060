#pragma once
#include <stdio.h>
#include <stdbool.h>
#define LOG_TRACE(...) ((void)0)
#define LOG_TRACE_LEVEL(x) 0
#define LOG_TRACE_DIRECT_INIT() ((void)0)
#define LOG_TRACE_PRINT(...) ((void)0)
#define LOG_TRACE_DIRECT(...) ((void)0)
#define TraceFile stderr
#define unlikely(x) (x)
#define LOG_WARN 1
#define Log_Printf(l,...) fprintf(stderr,__VA_ARGS__)
