/* New AddissOS adapter glue; not copied from DOSBox-X. */
#include "cpu_backend.h"
#include <string.h>
void dbx_cpu_reset(dbx_cpu_state *cpu) {
 if (!cpu) return;
 memset(cpu,0,sizeof(*cpu));
 cpu->flags=DBX_FLAG_FIXED|DBX_FLAG_IF;
}
uint8_t dbx_bus_in8(const dbx_machine_bus *bus,uint16_t port) {
 return (bus && bus->in8)?bus->in8(bus->opaque,port):0xFFu;
}
void dbx_bus_out8(const dbx_machine_bus *bus,uint16_t port,uint8_t value) {
 if (bus && bus->out8) bus->out8(bus->opaque,port,value);
}
int dbx_bus_interrupt(const dbx_machine_bus *bus,dbx_cpu_state *cpu,uint8_t vector) {
 if (!bus || !bus->interrupt || !cpu) return -1;
 return bus->interrupt(bus->opaque,cpu,vector);
}
