#pragma once
#define C__CPU 1
#define C__MCH 2
#define C_MiNT 3
static inline int Getcookie(long c,long*v){ if(c==C__CPU){*v=60;return 0;} return -1; }
