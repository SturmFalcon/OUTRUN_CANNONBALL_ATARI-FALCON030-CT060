#pragma once
#define DEBUG_ALWAYS 0
#define DebugUI(x) ((void)0)
#define REASON_DSP_EXCEPTION 0
#include <stdbool.h>
static struct{struct{int nExceptionDebugMask;} Debugger;} ConfigureParams; static int ExceptionDebugMask; 
#define EXCEPT_DSP 1
