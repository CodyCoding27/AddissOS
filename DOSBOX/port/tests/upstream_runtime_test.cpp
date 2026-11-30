#include "upstream_runtime.h"
#include <cstdio>
#include <cstring>
static uint8_t memory_image[1u<<20];

static bool run_arithmetic_memory() {
 std::memset(memory_image,0,sizeof(memory_image));
 if(dbx8086_init(memory_image,sizeof(memory_image))!=0) return false;
 const uint8_t p[]={0xB8,0x34,0x12,0x05,0x01,0x00,
                    0xBB,0x00,0x20,0x89,0x07};
 std::memcpy(memory_image,p,sizeof(p));
 if(dbx8086_run(4)!=0) return false;
 dbx8086_state s;
 if(dbx8086_get_state(&s)!=0) return false;
 uint16_t m=(uint16_t)memory_image[0x2000]|((uint16_t)memory_image[0x2001]<<8);
 if(s.ax!=0x1235||s.bx!=0x2000||m!=0x1235||s.ip!=sizeof(p)||s.faulted) return false;
 std::printf("PASS runtime: MOV/ADD/ModR-M memory write; %u instructions\n",s.instructions);
 return true;
}

static bool run_rep_movsb() {
 std::memset(memory_image,0,sizeof(memory_image));
 if(dbx8086_init(memory_image,sizeof(memory_image))!=0) return false;
 const uint8_t p[]={0xB9,0x03,0x00,0xBE,0x00,0x01,0xBF,0x00,0x02,0xF3,0xA4};
 std::memcpy(memory_image,p,sizeof(p));
 memory_image[0x100]='A';memory_image[0x101]='B';memory_image[0x102]='C';
 if(dbx8086_run(7)!=0) return false;
 dbx8086_state s;
 if(dbx8086_get_state(&s)!=0) return false;
 if(s.cx!=0||s.si!=0x103||s.di!=0x203||s.ip!=sizeof(p)||
    memory_image[0x200]!='A'||memory_image[0x201]!='B'||memory_image[0x202]!='C'||s.faulted) {
  std::printf("REP state CX=%04x SI=%04x DI=%04x IP=%04x bytes=%02x%02x%02x fault=%u\n",s.cx,s.si,s.di,s.ip,memory_image[0x200],memory_image[0x201],memory_image[0x202],s.faulted);
  return false;
 }
 std::puts("PASS runtime: REP MOVSB copied three bytes and updated CX/SI/DI");
 return true;
}

static bool run_conditional_branch() {
 std::memset(memory_image,0,sizeof(memory_image));
 if(dbx8086_init(memory_image,sizeof(memory_image))!=0) return false;
 const uint8_t p[]={0xB8,0x01,0x00,0x2D,0x01,0x00,0x75,0x02,0xBB,0x78,0x56};
 std::memcpy(memory_image,p,sizeof(p));
 if(dbx8086_run(4)!=0) return false;
 dbx8086_state s;
 if(dbx8086_get_state(&s)!=0) return false;
 if(s.ax!=0||s.bx!=0x5678||s.ip!=sizeof(p)||s.faulted) return false;
 std::puts("PASS runtime: SUB flags and conditional branch");
 return true;
}

static int int21_handler(void *opaque,uint8_t vector,dbx8086_state *s) {
 int *count=(int *)opaque;
 if(vector!=0x21) return -1;
 ++*count;s->ax=0xbeefu;return 0;
}

static bool run_interrupt_callback() {
 std::memset(memory_image,0,sizeof(memory_image));
 if(dbx8086_init(memory_image,sizeof(memory_image))!=0) return false;
 const uint8_t p[]={0xcd,0x21,0x90};
 std::memcpy(memory_image,p,sizeof(p));
 int count=0;
 dbx8086_set_interrupt_handler(int21_handler,&count);
 int rr=dbx8086_run(2);
 dbx8086_state s;
 if(dbx8086_get_state(&s)!=0) return false;
 if(rr!=0||count!=1||s.ax!=0xbeef||s.ip!=3||s.faulted) {
  std::printf("INT state result=%d calls=%d AX=%04x IP=%04x fault=%u\\n",rr,count,s.ax,s.ip,s.faulted);
  return false;
 }
 std::puts("PASS runtime: software INT callback and register round-trip");
 return true;
}

struct io_probe { unsigned reads,writes;uint16_t port;uint32_t value;uint8_t width; };
static uint32_t io_probe_read(void *opaque,uint16_t port,uint8_t width) {
 io_probe *p=(io_probe *)opaque;++p->reads;
 return (port==0x1234&&width==1)?0x5au:0xffu;
}
static void io_probe_write(void *opaque,uint16_t port,uint32_t value,uint8_t width) {
 io_probe *p=(io_probe *)opaque;++p->writes;p->port=port;p->value=value;p->width=width;
}
static bool run_io_callbacks() {
 std::memset(memory_image,0,sizeof(memory_image));
 if(dbx8086_init(memory_image,sizeof(memory_image))!=0) return false;
 const uint8_t p[]={0xba,0x34,0x12,0xec,0xba,0x35,0x12,0xee};
 std::memcpy(memory_image,p,sizeof(p));
 io_probe probe={0};
 dbx8086_set_io_handlers(io_probe_read,io_probe_write,&probe);
 if(dbx8086_run(4)!=0) return false;
 dbx8086_state s;
 if(dbx8086_get_state(&s)!=0||s.ax%256!=0x5a||probe.reads!=1||
    probe.writes!=1||probe.port!=0x1235||probe.value!=0x5a||probe.width!=1||s.faulted) return false;
 std::puts("PASS runtime: IN/OUT use the sandboxed I/O bus callbacks");
 return true;
}

static bool run_hlt() {
 std::memset(memory_image,0,sizeof(memory_image));
 if(dbx8086_init(memory_image,sizeof(memory_image))!=0) return false;
 memory_image[0]=0xf4;
 if(dbx8086_run(1)!=1) return false;
 dbx8086_state s;
 if(dbx8086_get_state(&s)!=0||!s.halted||s.faulted) return false;
 std::puts("PASS runtime: HLT stops bounded execution");
 return true;
}

static bool run_20bit_wrap() {
 std::memset(memory_image,0,sizeof(memory_image));
 if(dbx8086_init(memory_image,sizeof(memory_image))!=0) return false;
 const uint8_t p[]={0xBB,0x00,0x02,0xB8,0xEF,0xBE,0x89,0x07};
 std::memcpy(memory_image,p,sizeof(p));
 dbx8086_state initial={};
 initial.cs=0xffff;initial.ds=0xffff;initial.ss=0;initial.sp=0xff00;initial.flags=2;initial.ip=0x0010;
 if(dbx8086_set_state(&initial)!=0||dbx8086_run(3)!=0) return false;
 dbx8086_state s;
 if(dbx8086_get_state(&s)!=0) return false;
 uint16_t wrapped=(uint16_t)memory_image[0x1f0]|((uint16_t)memory_image[0x1f1]<<8);
 if(s.ax!=0xbeef||s.bx!=0x0200||s.ip!=0x0018||wrapped!=0xbeef||s.faulted) return false;
 std::puts("PASS runtime: 20-bit real-mode address wrap at 1 MiB");
 return true;
}

int main() {
 if(!run_arithmetic_memory()) { std::puts("FAIL runtime arithmetic/memory"); return 1; }
 if(!run_rep_movsb()) { std::puts("FAIL runtime REP MOVSB"); return 2; }
 if(!run_conditional_branch()) { std::puts("FAIL runtime conditional branch"); return 3; }
 if(!run_20bit_wrap()) { std::puts("FAIL runtime 20-bit wrap"); return 4; }
 if(!run_interrupt_callback()) { std::puts("FAIL runtime interrupt callback"); return 5; }
 if(!run_hlt()) { std::puts("FAIL runtime HLT"); return 6; }
 if(!run_io_callbacks()) { std::puts("FAIL runtime I/O callbacks"); return 7; }
}
