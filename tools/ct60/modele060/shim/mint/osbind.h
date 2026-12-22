#pragma once
#ifdef __cplusplus
extern "C" {
#endif
long Mxalloc(long n, int mode); void* Physbase(void); long VsetMode(int); 
static inline long Cconin(void){return 0;} static inline long Super(void*){return 0;} static inline void SuperToUser(void*){}
static inline void Vsync(void){} static inline void Pterm(int){} static inline long Dcreate(const char*){return 0;}
#ifdef __cplusplus
}
#endif
