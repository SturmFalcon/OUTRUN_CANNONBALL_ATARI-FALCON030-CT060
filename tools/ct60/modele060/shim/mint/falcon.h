#pragma once
#define BPS16 4
#define COL40 0
#define VGA 0x10
#define VERTFLAG 0x100
#define OVERSCAN 0x40
#define PAL 0x20
extern "C" { long VsetMode(int); long VgetMonitor(void); long VgetSize(int); void VsetScreen(long,long,short,short); }
