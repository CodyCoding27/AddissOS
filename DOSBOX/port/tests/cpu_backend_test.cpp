#include "cpu_backend.h"
#include <stdio.h>
#include <string.h>
struct TestBus { uint16_t last_port; uint8_t last_value; unsigned calls; };
static uint8_t test_in(void *p,uint16_t port) {
 TestBus *b=(TestBus*)p; b->last_port=port; ++b->calls; return 0x5A;
}
static void test_out(void *p,uint16_t port,uint8_t value) {
 TestBus *b=(TestBus*)p; b->last_port=port; b->last_value=value; ++b->calls;
}
static int test_int(void *p,dbx_cpu_state *cpu,uint8_t vector) {
 TestBus *b=(TestBus*)p; b->last_value=vector; ++b->calls; cpu->ax=0xBEEF; return 0;
}
int main() {
 dbx_cpu_state cpu; memset(&cpu,0xCC,sizeof(cpu)); dbx_cpu_reset(&cpu);
 if (cpu.flags!=(DBX_FLAG_FIXED|DBX_FLAG_IF)||cpu.cs||cpu.ip||cpu.halted) return 1;
 TestBus state={0,0,0}; dbx_machine_bus bus={&state,test_in,test_out,test_int};
 if (dbx_bus_in8(&bus,0x60)!=0x5A||state.last_port!=0x60) return 2;
 dbx_bus_out8(&bus,0x3F8,0x41);
 if (state.last_port!=0x3F8||state.last_value!=0x41) return 3;
 if (dbx_bus_interrupt(&bus,&cpu,0x21)!=0||cpu.ax!=0xBEEF||state.last_value!=0x21) return 4;
 if (dbx_bus_in8(0,0)!=0xFF||dbx_bus_interrupt(0,&cpu,0x10)==0) return 5;
 puts("PASS CPU reset and machine bus callbacks"); return 0;
}
