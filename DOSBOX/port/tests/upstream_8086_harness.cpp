#include <cstdio>
#include <cstdint>
#include <cstdarg>
#include <cstring>
#include "cpu.h"
#include "paging.h"
#include "lazyflags.h"
#include "logging.h"

extern Bits CPU_Core8086_Normal_Run(void);

CPU_Regs cpu_regs{};
Segments Segs{};
CPUBlock cpu{};
PagingBlock paging{};
cpu_cycles_count_t CPU_Cycles = 0;
cpu_cycles_count_t CPU_CycleLeft = 0;
cpu_cycles_count_t CPU_CycleMax = 0;
cpu_cycles_count_t CPU_CyclesSet = 0;
unsigned char CPU_ArchitectureType = CPU_ARCHTYPE_8086;
int cpu_rep_max = 0;
Bitu PIC_IRQCheck = 0;
Bitu cycle_count = 0;
bool do_lds_wraparound = true;
bool ignore_opcode_63 = false;
CPU_Decoder *cpudecoder = nullptr;
uint8_t memory_image[1u << 20];
uint16_t mem_unalignedreadw(const LinearPt a) { return (uint16_t)memory_image[a] | ((uint16_t)memory_image[(a+1u)&0xfffffu] << 8); }
uint32_t mem_unalignedreadd(const LinearPt a) { return (uint32_t)mem_unalignedreadw(a) | ((uint32_t)mem_unalignedreadw((a+2u)&0xfffffu) << 16); }
void mem_unalignedwritew(const LinearPt a, const uint16_t v) { memory_image[a]=v&0xff; memory_image[(a+1u)&0xfffffu]=v>>8; }
void mem_unalignedwrited(const LinearPt a, const uint32_t v) { mem_unalignedwritew(a,(uint16_t)v); mem_unalignedwritew((a+2u)&0xfffffu,(uint16_t)(v>>16)); }

void LOG::operator()(char const *, ...) {}
void DEBUG_ShowMsg(char const *, ...) {}
void Descriptor::Load(LinearPt) {}
void Descriptor::Save(LinearPt) {}
void DescriptorTable::SaveState(std::ostream &) {}
void DescriptorTable::LoadState(std::istream &) {}
void GDTDescriptorTable::SaveState(std::ostream &) {}
void GDTDescriptorTable::LoadState(std::istream &) {}

void CPU_SetFlags(Bitu word, Bitu mask) {
    cpu_regs.flags = (cpu_regs.flags & ~mask) | (word & mask);
}
bool CPU_SetSegGeneral(SegNames seg, uint16_t value) {
    SegSet16((Bitu)seg, value);
    return false;
}
bool CPU_PopSeg(SegNames, bool) { return false; }
void CPU_Push16(uint16_t value) {
    reg_sp = (uint16_t)(reg_sp - 2);
    mem_writew_inline(SegPhys(ss) + reg_sp, value);
}
uint16_t CPU_Pop16(void) {
    uint16_t value = mem_readw_inline(SegPhys(ss) + reg_sp);
    reg_sp = (uint16_t)(reg_sp + 2);
    return value;
}
void CPU_Push32(uint32_t value) { CPU_Push16((uint16_t)value); CPU_Push16((uint16_t)(value >> 16)); }
uint32_t CPU_Pop32(void) { uint32_t lo=CPU_Pop16(); return lo | ((uint32_t)CPU_Pop16()<<16); }
void CPU_Interrupt(Bitu, Bitu, uint32_t) {}
void CPU_Exception(Bitu, Bitu) {}
void CPU_DebugException(uint32_t, Bitu) {}
bool CPU_IO_Exception(Bitu, Bitu) { return false; }
bool CPU_CLI(void) { cpu_regs.flags &= ~FLAG_IF; return false; }
bool CPU_STI(void) { cpu_regs.flags |= FLAG_IF; return false; }
void CPU_HLT(uint32_t) { CPU_Cycles = 0; }
void CPU_JMP(bool, Bitu, Bitu, uint32_t) {}
void CPU_CALL(bool, Bitu, Bitu, uint32_t) {}
void CPU_RET(bool, Bitu, uint32_t) {}
void CPU_IRET(bool, uint32_t) {}
bool CPU_POPF(Bitu) { CPU_SetFlags(CPU_Pop16(), 0xffffu); return false; }
bool CPU_PUSHF(Bitu) { CPU_Push16((uint16_t)reg_flags); return false; }
uint16_t IO_ReadB(Bitu) { return 0xff; }
uint16_t IO_ReadW(Bitu) { return 0xffff; }
uint32_t IO_ReadD(Bitu) { return 0xffffffffu; }
void IO_WriteB(Bitu, uint8_t) {}
void IO_WriteW(Bitu, uint16_t) {}
void IO_WriteD(Bitu, uint32_t) {}
bool FPU_WaitException(void) { return false; }
bool FPU_CoprocessorException(void) { return false; }
bool FPU_NumericException() { return false; }
bool FPU_NumericExceptionWithContext(uint32_t, uint16_t) { return false; }

static bool run_test() {
    std::memset(memory_image, 0, sizeof(memory_image));
    std::memset(&cpu_regs, 0, sizeof(cpu_regs));
    std::memset(&Segs, 0, sizeof(Segs));
    for (unsigned i=0; i<256; ++i) {
        paging.tlb.read[i] = memory_image;
        paging.tlb.write[i] = memory_image;
        paging.tlb.phys_page[i] = i;
    }
    SegSet16(cs, 0);
    SegSet16(ds, 0);
    SegSet16(ss, 0);
    reg_sp = 0xff00;
    reg_flags = 0x0002;
    reg_eip = 0;
    // MOV AX,1234h; ADD AX,1; MOV BX,2000h; MOV [BX],AX
    const uint8_t program[] = {0xB8,0x34,0x12, 0x05,0x01,0x00, 0xBB,0x00,0x20, 0x89,0x07};
    std::memcpy(memory_image, program, sizeof(program));
    CPU_Cycles = 4;
    CPU_Core8086_Normal_Run();
    const uint16_t stored = (uint16_t)memory_image[0x2000] |
                            ((uint16_t)memory_image[0x2001] << 8);
    if (reg_ax != 0x1235 || reg_bx != 0x2000 || stored != 0x1235 || reg_eip != sizeof(program)) {
        std::fprintf(stderr, "FAIL regs ax=%04x bx=%04x mem=%04x ip=%04x\n",
                     reg_ax, reg_bx, stored, (unsigned)reg_eip);
        return false;
    }
    std::puts("PASS upstream DOSBox-X 8086 decoder: MOV immediate, ADD, ModR/M memory write");

    std::memset(memory_image, 0, sizeof(memory_image));
    std::memset(&cpu_regs, 0, sizeof(cpu_regs));
    SegSet16(cs, 0);
    SegSet16(ds, 0);
    SegSet16(es, 0);
    cpu.direction = 1;
    reg_sp = 0xff00;
    reg_flags = 0x0002;
    reg_eip = 0;
    // MOV CX,3; MOV SI,0100h; MOV DI,0200h; REP MOVSB
    const uint8_t string_program[] = {
        0xB9,0x03,0x00, 0xBE,0x00,0x01, 0xBF,0x00,0x02, 0xF3,0xA4
    };
    std::memcpy(memory_image, string_program, sizeof(string_program));
    memory_image[0x100] = 'A';
    memory_image[0x101] = 'B';
    memory_image[0x102] = 'C';
    CPU_Cycles = 7;
    cpu_rep_max = 10;
    CPU_Core8086_Normal_Run();
    if (reg_cx != 0 || reg_si != 0x0103 || reg_di != 0x0203 ||
        memory_image[0x200] != 'A' || memory_image[0x201] != 'B' ||
        memory_image[0x202] != 'C' || reg_eip != sizeof(string_program)) {
        std::fprintf(stderr, "FAIL REP MOVSB cx=%04x si=%04x di=%04x ip=%04x bytes=%02x%02x%02x\\n",
                     reg_cx, reg_si, reg_di, (unsigned)reg_eip,
                     memory_image[0x200], memory_image[0x201], memory_image[0x202]);
        return false;
    }
    std::puts("PASS upstream DOSBox-X 8086 decoder: REP MOVSB");

    std::memset(memory_image, 0, sizeof(memory_image));
    std::memset(&cpu_regs, 0, sizeof(cpu_regs));
    SegSet16(cs, 0);
    reg_flags = 0x0002;
    reg_eip = 0;
    // MOV AX,1; SUB AX,1; JNZ +2 (not taken); MOV BX,5678h
    const uint8_t branch_program[] = {
        0xB8,0x01,0x00, 0x2D,0x01,0x00, 0x75,0x02, 0xBB,0x78,0x56
    };
    std::memcpy(memory_image, branch_program, sizeof(branch_program));
    CPU_Cycles = 4;
    CPU_Core8086_Normal_Run();
    if (reg_ax != 0 || reg_bx != 0x5678 || reg_eip != sizeof(branch_program)) {
        std::fprintf(stderr, "FAIL conditional branch ax=%04x bx=%04x ip=%04x\\n",
                     reg_ax, reg_bx, (unsigned)reg_eip);
        return false;
    }
    std::puts("PASS upstream DOSBox-X 8086 decoder: arithmetic flags and conditional branch");
    return true;
}

int main() {
    return run_test() ? 0 : 1;
}
