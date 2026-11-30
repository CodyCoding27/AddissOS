/* AddissOS glue for the upstream DOSBox-X 8086 decoder.
 * The upstream sources remain unmodified in ../source/dosbox-x-master.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "upstream_runtime.h"
#include "cpu.h"
#include "paging.h"
#include "lazyflags.h"
#include "logging.h"
#include <stddef.h>
#include <stdint.h>

extern Bits CPU_Core8086_Normal_Run(void);

/* The decoder never allocates. This sized-delete hook satisfies the
 * deleting-destructor entry in DOSBox-X's descriptor-table vtables; there
 * is deliberately no heap allocator in the freestanding 8086 runtime. */
void operator delete(void *, size_t) noexcept {}

CPU_Regs cpu_regs = {};
Segments Segs = {};
CPUBlock cpu = {};
PagingBlock paging = {};
cpu_cycles_count_t CPU_Cycles = 0;
cpu_cycles_count_t CPU_CycleLeft = 0;
cpu_cycles_count_t CPU_CycleMax = 0;
cpu_cycles_count_t CPU_CyclesSet = 0;
unsigned char CPU_ArchitectureType = CPU_ARCHTYPE_80186;
CPU_Decoder *cpudecoder = 0;
int cpu_rep_max = 64;
Bitu PIC_IRQCheck = 0;
Bitu cycle_count = 0;
bool do_lds_wraparound = true;
bool ignore_opcode_63 = false;

static uint8_t *bus_memory = 0;
static uint32_t bus_memory_size = 0;
static dbx8086_interrupt_fn interrupt_handler = 0;
static void *interrupt_opaque = 0;
static dbx8086_io_read_fn io_read_handler = 0;
static dbx8086_io_write_fn io_write_handler = 0;
static void *io_opaque = 0;
static uint32_t executed_instructions = 0;
static uint8_t halted = 0;
static uint8_t faulted = 0;
static uint8_t last_interrupt = 0xffu;
static uint8_t last_exception = 0xffu;

static uint32_t phys(uint32_t a) {
 if (!bus_memory_size) return 0;
 return a & 0x000fffffu;
}
uint16_t mem_unalignedreadw(const LinearPt a) {
 uint32_t p=phys(a),q=phys(a+1u);
 return (uint16_t)bus_memory[p] | ((uint16_t)bus_memory[q]<<8);
}
uint32_t mem_unalignedreadd(const LinearPt a) {
 return (uint32_t)mem_unalignedreadw(a) |
        ((uint32_t)mem_unalignedreadw(a+2u)<<16);
}
void mem_unalignedwritew(const LinearPt a,const uint16_t v) {
 bus_memory[phys(a)]=(uint8_t)v;
 bus_memory[phys(a+1u)]=(uint8_t)(v>>8);
}
void mem_unalignedwrited(const LinearPt a,const uint32_t v) {
 mem_unalignedwritew(a,(uint16_t)v);
 mem_unalignedwritew(a+2u,(uint16_t)(v>>16));
}

void LOG::operator()(char const *, ...) {}
void DEBUG_ShowMsg(char const *, ...) {}
void Descriptor::Load(LinearPt a) {
 saved.fill[0]=mem_unalignedreadd(a);
 saved.fill[1]=mem_unalignedreadd(a+4u);
}
void Descriptor::Save(LinearPt a) {
 mem_unalignedwrited(a,saved.fill[0]);
 mem_unalignedwrited(a+4u,saved.fill[1]);
}
void DescriptorTable::SaveState(std::ostream &) {}
void DescriptorTable::LoadState(std::istream &) {}
void GDTDescriptorTable::SaveState(std::ostream &) {}
void GDTDescriptorTable::LoadState(std::istream &) {}

void CPU_SetFlags(Bitu word,Bitu mask) {
 if(CPU_ArchitectureType<=CPU_ARCHTYPE_80186){word|=0xF000u;mask|=0xF000u;}
 cpu_regs.flags=(cpu_regs.flags&~mask)|(word&mask)|2u;
 cpu.direction=1-(Bits)((cpu_regs.flags&FLAG_DF)>>9u);
}
bool CPU_SetSegGeneral(SegNames s,uint16_t v) {
 SegSet16((Bitu)s,v); return false;
}
bool CPU_PopSeg(SegNames s,bool) { uint16_t v=CPU_Pop16(); SegSet16((Bitu)s,v); return false; }
void CPU_Push16(uint16_t v) {
 reg_sp=(uint16_t)(reg_sp-2u);
 mem_writew_inline(SegPhys(ss)+reg_sp,v);
}
uint16_t CPU_Pop16(void) {
 uint16_t v=mem_readw_inline(SegPhys(ss)+reg_sp);
 reg_sp=(uint16_t)(reg_sp+2u); return v;
}
void CPU_Push32(uint32_t v) { CPU_Push16((uint16_t)v); CPU_Push16((uint16_t)(v>>16)); }
uint32_t CPU_Pop32(void) { uint32_t lo=CPU_Pop16(); return lo|((uint32_t)CPU_Pop16()<<16); }
void CPU_Interrupt(Bitu n,Bitu,uint32_t oldeip) {
 last_interrupt=(uint8_t)n;
 FillFlags();
 dbx8086_state s;
 if (dbx8086_get_state(&s)==0 && interrupt_handler) {
  /* The decoder keeps its current IP in a private fetch cursor until the
   * instruction boundary. GETIP is the correct return address for INT. */
  s.ip=(uint16_t)oldeip;
  int action=interrupt_handler(interrupt_opaque,(uint8_t)n,&s);
  if(action==0){dbx8086_set_state(&s);if(halted)CPU_Cycles=0;}
  else if(action==1){
   uint32_t v=(uint32_t)n*4u;
   uint16_t off=mem_readw_inline(v),sg=mem_readw_inline(v+2u);
   if(!off&&!sg)faulted=1;
   else {CPU_Push16((uint16_t)reg_flags);CPU_Push16(SegValue(cs));CPU_Push16((uint16_t)oldeip);reg_flags&=~(FLAG_IF|FLAG_TF);cpu.direction=1;SegSet16(cs,sg);reg_eip=off;}
  }else faulted=1;
 } else faulted=1;
}
void CPU_Exception(Bitu n,Bitu) { last_exception=(uint8_t)n; faulted=1; }
void CPU_DebugException(uint32_t n,Bitu) { last_exception=(uint8_t)n; faulted=1; }
bool CPU_IO_Exception(Bitu,Bitu) { return false; }
bool CPU_CLI(void) { reg_flags&=~FLAG_IF; return false; }
bool CPU_STI(void) { reg_flags|=FLAG_IF; return false; }
void CPU_HLT(uint32_t) { halted=1; CPU_Cycles=0; }
void CPU_JMP(bool,Bitu selector,Bitu offset,uint32_t) {
 SegSet16(cs,(uint16_t)selector);reg_eip=(uint16_t)offset;
}
void CPU_CALL(bool,Bitu selector,Bitu offset,uint32_t oldeip) {
 CPU_Push16(SegValue(cs));CPU_Push16((uint16_t)oldeip);
 SegSet16(cs,(uint16_t)selector);reg_eip=(uint16_t)offset;
}
void CPU_RET(bool,Bitu bytes,uint32_t) {
 uint16_t newip=CPU_Pop16(),newcs=CPU_Pop16();
 reg_sp=(uint16_t)(reg_sp+(uint16_t)bytes);SegSet16(cs,newcs);reg_eip=newip;
}
void CPU_IRET(bool,uint32_t) {
 FillFlags();uint16_t newip=CPU_Pop16(),newcs=CPU_Pop16(),newflags=CPU_Pop16();
 SegSet16(cs,newcs);reg_eip=newip;CPU_SetFlags(newflags,0xffffu);
}
void CPU_ENTER(bool,Bitu bytes,Bitu level) {
 uint16_t frame=reg_bp;CPU_Push16(frame);uint16_t frame_temp=reg_sp;
 if(level){for(Bitu i=1;i<level;i++){frame=(uint16_t)(frame-2u);CPU_Push16(mem_readw_inline(SegPhys(ss)+frame));}CPU_Push16(frame_temp);}
 reg_bp=frame_temp;reg_sp=(uint16_t)(reg_sp-(uint16_t)bytes);
}
bool CPU_POPF(Bitu) { CPU_SetFlags(CPU_Pop16(),0xffffu); return false; }
bool CPU_PUSHF(Bitu) { CPU_Push16((uint16_t)reg_flags); return false; }
uint16_t IO_ReadB(Bitu p) { return io_read_handler?(uint8_t)io_read_handler(io_opaque,(uint16_t)p,1):0xffu; }
uint16_t IO_ReadW(Bitu p) { return io_read_handler?(uint16_t)io_read_handler(io_opaque,(uint16_t)p,2):0xffffu; }
uint32_t IO_ReadD(Bitu p) { return io_read_handler?io_read_handler(io_opaque,(uint16_t)p,4):0xffffffffu; }
void IO_WriteB(Bitu p,uint8_t v) { if(io_write_handler)io_write_handler(io_opaque,(uint16_t)p,v,1); }
void IO_WriteW(Bitu p,uint16_t v) { if(io_write_handler)io_write_handler(io_opaque,(uint16_t)p,v,2); }
void IO_WriteD(Bitu p,uint32_t v) { if(io_write_handler)io_write_handler(io_opaque,(uint16_t)p,v,4); }
bool FPU_WaitException(void) { return false; }
bool FPU_CoprocessorException(void) { return false; }

static void setup_tlb(void) {
 /* 8086 real-mode addresses can reach 0x10FFEF before the 20-bit bus
  * wraps. Bias each TLB entry so linear page N resolves into the same
  * 1 MiB backing store without requiring a mirrored second megabyte. */
 for (uint32_t i=0;i<272u;i++) {
  uintptr_t bias=(i<256u)?0u:0x00100000u;
  HostPt base=reinterpret_cast<HostPt>(reinterpret_cast<uintptr_t>(bus_memory)-bias);
  paging.tlb.read[i]=base;
  paging.tlb.write[i]=base;
  paging.tlb.phys_page[i]=i;
  paging.tlb.readhandler[i]=0;
  paging.tlb.writehandler[i]=0;
 }
}
extern "C" int dbx8086_init(uint8_t *memory,uint32_t size) {
 if (!memory || size<0x100000u) return -1;
 bus_memory=memory; bus_memory_size=size;
 for (unsigned i=0;i<sizeof(cpu_regs);i++) reinterpret_cast<uint8_t*>(&cpu_regs)[i]=0;
 for (unsigned i=0;i<sizeof(Segs);i++) reinterpret_cast<uint8_t*>(&Segs)[i]=0;
 for(unsigned i=0;i<8;i++){Segs.limit[i]=0xffffffffu;Segs.expanddown[i]=false;}
 SegSet16(cs,0); SegSet16(ds,0); SegSet16(es,0); SegSet16(ss,0);
 reg_sp=0xff00; reg_flags=0xf002; reg_eip=0;
 cpu.direction=1; cpu.pmode=false; cpu.cpl=0; cpu.mpl=0; cpu.cr0=0; cpu.cr4=0;
 cpu.masks.eflags=0; cpu.stack.mask=0xffffu; cpu.stack.notmask=0; cpu.stack.big=false;
 cpu.code.big=false; cpu.hlt.cs=0; cpu.hlt.eip=0; cpu.hlt.old_decoder=0;
 cpu.exception.which=0; cpu.exception.error=0; cpu.trap_skip=false;
 for(unsigned i=0;i<8;i++){cpu.drx[i]=0;cpu.trx[i]=0;}
 cpu.gdt.SetBase(0); cpu.gdt.SetLimit(0); cpu.gdt.LLDT(0);
 cpu.idt.SetBase(0); cpu.idt.SetLimit(0);
 paging.enabled=false;
 setup_tlb(); CPU_ArchitectureType=CPU_ARCHTYPE_80186;
 CPU_Cycles=0; CPU_CycleLeft=0; cycle_count=0; halted=0; faulted=0;last_interrupt=0xffu;last_exception=0xffu;
 executed_instructions=0; cpudecoder=&CPU_Core8086_Normal_Run;
 return 0;
}
extern "C" void dbx8086_set_interrupt_handler(dbx8086_interrupt_fn fn,void *opaque) {
 interrupt_handler=fn; interrupt_opaque=opaque;
}
extern "C" void dbx8086_set_io_handlers(dbx8086_io_read_fn read_fn,dbx8086_io_write_fn write_fn,void *opaque) {
 io_read_handler=read_fn;io_write_handler=write_fn;io_opaque=opaque;
}
extern "C" int dbx8086_set_state(const dbx8086_state *s) {
 if(!s||!bus_memory)return -1;
 reg_ax=s->ax;reg_cx=s->cx;reg_dx=s->dx;reg_bx=s->bx;
 reg_sp=s->sp;reg_bp=s->bp;reg_si=s->si;reg_di=s->di;
 SegSet16(es,s->es);SegSet16(cs,s->cs);SegSet16(ss,s->ss);SegSet16(ds,s->ds);
 reg_eip=s->ip;reg_flags=(Bitu)(s->flags|0xf002u);cpu.direction=1-(Bits)((reg_flags&FLAG_DF)>>9u);
 halted=s->halted;faulted=s->faulted;return 0;
}
extern "C" int dbx8086_get_state(dbx8086_state *s) {
 if(!s||!bus_memory)return -1;
 s->ax=reg_ax;s->cx=reg_cx;s->dx=reg_dx;s->bx=reg_bx;
 s->sp=reg_sp;s->bp=reg_bp;s->si=reg_si;s->di=reg_di;
 s->es=SegValue(es);s->cs=SegValue(cs);s->ss=SegValue(ss);s->ds=SegValue(ds);
 s->ip=reg_ip;s->flags=(uint16_t)reg_flags;
 s->instructions=executed_instructions;s->halted=halted;s->faulted=faulted;s->last_interrupt=last_interrupt;s->last_exception=last_exception;
 return 0;
}
extern "C" int dbx8086_run(uint32_t budget) {
 if(!bus_memory||faulted)return -1;
 if(halted)return 1;
 if(!budget)return 0;
 CPU_Cycles=(cpu_cycles_count_t)budget;
 cycle_count=0;
 CPU_Core8086_Normal_Run();
 executed_instructions+=(uint32_t)cycle_count;
 if(faulted)return -2;
 return halted?1:0;
}
