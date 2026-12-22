#ifndef __ASSEMBLER__

#include <cstdint>
void sim_tx(uint32_t); 
struct SimTx{ void operator=(uint32_t v) const { sim_tx(v);} };
static const SimTx HOST_TX{};
#define HOST_ISR ((uint8_t)0xff)
extern int16_t sim_rx16;
#define HOST_RX16 sim_rx16
extern uint8_t sim_icr; 
#define HOST_ICR sim_icr
#define HOST_RXH 0xfa
#endif
