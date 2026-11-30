#include <stdint.h>
#include "dos.h"
#include "fat32.h"
#include "vga.h"
#include "ports.h"
#include "keyboard.h"
#include "timer.h"
#include "DOSBOX/port/include/guest_memory.h"
#include "DOSBOX/port/include/upstream_runtime.h"

/* DOSBox-X port foundation: shared real-mode RAM/address translation. */
static dbx_guest_memory dosbox_guest_memory;

/* Small, bounded 8086 .COM interpreter. It is not a complete DOS machine. */
#define DOS_MEM_SIZE 0x100000u
#define DOS_FILE_LIMIT 1048576u
/* DOS exposes 20 default handles: 0..4 are standard devices, 5..19 are files. */
#define DOS_HANDLE_COUNT 15u
#define DOS_HANDLE_SIZE 524288u
#define DOS_MEM_BLOCKS 32u
#define DOS_CONVENTIONAL_END 0xA0000u
#define DOS_PSP_SEG 0x1000u
#define DOS_LOAD_SEG 0x1010u
#define COM_LOAD  0x100u
#define DOS_BUDGET 10000000u
static uint8_t mem[DOS_MEM_SIZE];
static uint8_t dos_file[DOS_FILE_LIMIT];
static uint8_t dos_handle_data[DOS_HANDLE_COUNT][DOS_HANDLE_SIZE];
static uint32_t dos_handle_size[DOS_HANDLE_COUNT], dos_handle_pos[DOS_HANDLE_COUNT];
static uint8_t dos_handle_open[DOS_HANDLE_COUNT];
static uint16_t dos_dta_seg, dos_dta_off;
static uint8_t dos_exit_code, dos_current_drive;
static int dos_pending_key=-1;
struct dos_mem_block { uint16_t segment, paragraphs; uint8_t state; }; /* 1=free, 2=allocated */
static struct dos_mem_block dos_mem_blocks[DOS_MEM_BLOCKS];
static uint16_t dos_main_paragraphs, dos_main_minimum;
static uint16_t r[8]; /* AX,CX,DX,BX,SP,BP,SI,DI */
static uint16_t seg[4]; /* ES,CS,SS,DS */
static uint16_t ip;
static uint16_t flags;
static uint16_t seg_override;
static int has_seg_override;
static uint32_t steps;
static int finished, failed, zero_flag;
static int dos_use_upstream;
static uint8_t dos_virtual_ports[65536];
static uint8_t dos_vga_crtc_index,dos_vga_crtc[32],dos_vga_retrace;
static uint8_t dos_kbd_last_data;
static uint8_t dos_kbd_status;
static uint8_t dos_video_mode=3,dos_video_palette=0x30,dos_video_columns=80;
static uint32_t dos_video_render_tick=0xFFFFFFFFu;
/* Minimal PC/AT PIT + dual 8259 PIC models, entirely virtual. */
static uint32_t dos_pit_reload[3]={11932,65536,65536};
static uint32_t dos_pit_latch[3]={11932,0,0};
static uint8_t dos_pit_access[3]={3,3,3},dos_pit_mode[3]={3,3,3};
static uint8_t dos_pit_write_high[3],dos_pit_read_high[3];
static uint8_t dos_pit_latched[3];
static uint32_t dos_pit_epoch;
static uint8_t dos_pic_mask[2]={0xFF,0xFF};
static uint8_t dos_pic_irr[2],dos_pic_isr[2];
static uint8_t dos_pic_read_isr[2];

static uint16_t dos_pit_current(unsigned ch){
 uint32_t reload=dos_pit_reload[ch]?dos_pit_reload[ch]:65536u;
 uint32_t elapsed=timer_get_ticks()-dos_pit_epoch;
 /* AddissOS currently schedules at 100 Hz; model elapsed PIT clocks
    against the standard 1,193,182 Hz input clock. */
 uint32_t clocks=elapsed*11932u;
 if(dos_pit_mode[ch]==0) return clocks>=reload?0:(uint16_t)(reload-clocks);
 return (uint16_t)(reload-(clocks%reload));
}
static uint8_t dos_pic_read(unsigned chip){
 if(dos_pic_read_isr[chip]) return dos_pic_isr[chip];
 return dos_pic_irr[chip];
}
/* Guest IN/OUT is sandboxed: never forward arbitrary DOS port writes to host hardware. */
static uint32_t dos_io_read(void *opaque,uint16_t port,uint8_t width){
 (void)opaque;uint32_t value=0;
 for(uint8_t i=0;i<width;i++){
  uint16_t p=(uint16_t)(port+i);uint8_t b=dos_virtual_ports[p];
  if(p==0x3D4)b=dos_vga_crtc_index;
  else if(p==0x3D5)b=dos_vga_crtc[dos_vga_crtc_index&31u];
  else if(p==0x3DA){dos_vga_retrace^=0x09u;b=dos_vga_retrace;}
  else if(p>=0x40&&p<=0x42){
   unsigned ch=p-0x40;uint16_t count=dos_pit_latched[ch]?dos_pit_latch[ch]:dos_pit_current(ch);
   if(dos_pit_access[ch]==1)b=(uint8_t)count;
   else if(dos_pit_access[ch]==2)b=(uint8_t)(count>>8);
   else {b=dos_pit_read_high[ch]?(uint8_t)(count>>8):(uint8_t)count;dos_pit_read_high[ch]^=1;if(!dos_pit_read_high[ch])dos_pit_latched[ch]=0;}
  }
  else if(p==0x61){b=(uint8_t)((dos_virtual_ports[p]&0x03u)|0x20u);}
  else if(p==0x20||p==0x21)b=(p==0x20)?dos_pic_read(0):dos_pic_mask[0];
  else if(p==0xA0||p==0xA1)b=(p==0xA0)?dos_pic_read(1):dos_pic_mask[1];
  else if(p==0x60){
   uint8_t sc=0;
   if(keyboard_try_get_scancode(&sc))dos_kbd_last_data=sc;
   b=dos_kbd_last_data;
  }
  else if(p==0x64){
   b=(uint8_t)(dos_kbd_status | (keyboard_scancode_available()?0x01u:0u));
  }
  value|=(uint32_t)b<<((uint32_t)i*8u);
 }
 return value;
}
static void dos_io_write(void *opaque,uint16_t port,uint32_t value,uint8_t width){
 (void)opaque;
 for(uint8_t i=0;i<width;i++){
  uint16_t p=(uint16_t)(port+i);uint8_t b=(uint8_t)(value>>((uint32_t)i*8u));
  if(p>=0x40&&p<=0x42){
   unsigned ch=p-0x40;
   if(dos_pit_access[ch]==1){dos_pit_reload[ch]=(dos_pit_reload[ch]&0xFF00u)|b;dos_pit_epoch=timer_get_ticks();}
   else if(dos_pit_access[ch]==2){dos_pit_reload[ch]=(dos_pit_reload[ch]&0x00FFu)|((uint32_t)b<<8);dos_pit_epoch=timer_get_ticks();}
   else if(!dos_pit_write_high[ch]){dos_pit_reload[ch]=(dos_pit_reload[ch]&0xFF00u)|b;dos_pit_write_high[ch]=1;}
   else{dos_pit_reload[ch]=(dos_pit_reload[ch]&0x00FFu)|((uint32_t)b<<8);dos_pit_write_high[ch]=0;dos_pit_epoch=timer_get_ticks();}
   if(!dos_pit_reload[ch])dos_pit_reload[ch]=65536u;
  }
  else if(p==0x43){
   unsigned ch=(b>>6)&3u;
   if(ch<3){
    if(((b>>4)&3u)==0){dos_pit_latch[ch]=dos_pit_current(ch);dos_pit_latched[ch]=1;}
    else{dos_pit_access[ch]=(b>>4)&3u;dos_pit_mode[ch]=(b>>1)&7u;dos_pit_write_high[ch]=0;dos_pit_read_high[ch]=0;}
   }
  }
  else if(p==0x20||p==0xA0){
   unsigned chip=p==0x20?0u:1u;
   if(b==0x20)dos_pic_isr[chip]=0;
   else if((b&0x18u)==0x08u)dos_pic_read_isr[chip]=(b&1u)!=0;
  }
  else if(p==0x21||p==0xA1){dos_pic_mask[p==0x21?0:1]=b;}
  else if(p==0x61){dos_virtual_ports[p]=(uint8_t)(b&0x03u);}
  else if(p==0x3D9){dos_video_palette=b;dos_virtual_ports[p]=b;}
  else if(p==0x60){ /* guest keyboard data writes are isolated and ignored */ }
  else if(p==0x64){if(b==0xAA)dos_kbd_status=0;}
  else if(p==0x3D4)dos_vga_crtc_index=(uint8_t)(b&31u);
  else if(p==0x3D5){
   dos_vga_crtc[dos_vga_crtc_index&31u]=b;
   if((dos_vga_crtc_index&31u)==14u||(dos_vga_crtc_index&31u)==15u){
    uint16_t pos=(uint16_t)(((uint16_t)dos_vga_crtc[14]<<8)|dos_vga_crtc[15]);
    vga_set_cursor((uint8_t)((pos/80u)%25u),(uint8_t)(pos%80u));
   }
  }else dos_virtual_ports[p]=b;
 }
}

static void dos_sync_bda_clock(void){
 uint32_t ticks=timer_get_bios_ticks();
 mem[0x46C]=(uint8_t)ticks;
 mem[0x46D]=(uint8_t)(ticks>>8);
 mem[0x46E]=(uint8_t)(ticks>>16);
 mem[0x46F]=(uint8_t)(ticks>>24);
}
static uint32_t phys(uint16_t s,uint16_t o){return dbx_guest_phys_addr(&dosbox_guest_memory,s,o);}
static uint8_t fetch8(void){uint8_t v=mem[phys(seg[1],ip)];ip=(uint16_t)(ip+1);return v;}
static uint16_t fetch16(void){uint16_t a=fetch8();return (uint16_t)(a|((uint16_t)fetch8()<<8));}
static uint8_t get8(unsigned n){return n<4?(uint8_t)r[n]:(uint8_t)(r[n-4]>>8);}
static void set8(unsigned n,uint8_t v){if(n<4)r[n]=(uint16_t)((r[n]&0xFF00u)|v);else r[n-4]=(uint16_t)((r[n-4]&0x00FFu)|((uint16_t)v<<8));}
static void push(uint16_t v){r[4]=(uint16_t)(r[4]-2);uint32_t a=phys(seg[2],r[4]);mem[a]=v&255;mem[phys(seg[2],(uint16_t)(r[4]+1))]=v>>8;}
static uint16_t pop(void){uint32_t a=phys(seg[2],r[4]);uint16_t v=mem[a]|((uint16_t)mem[phys(seg[2],(uint16_t)(r[4]+1))]<<8);r[4]=(uint16_t)(r[4]+2);return v;}

#define FL_CF 0x0001u
#define FL_PF 0x0004u
#define FL_ZF 0x0040u
#define FL_SF 0x0080u
#define FL_OF 0x0800u
struct operand { int reg; unsigned index; uint16_t offset; uint32_t address; };
static struct operand decode_rm(uint8_t m){
 struct operand o;unsigned mod=m>>6,rm=m&7;o.reg=(mod==3);o.index=rm;o.offset=0;o.address=0;
 if(mod==3)return o;
 uint16_t base=0;int uses_bp=0;
 switch(rm){case 0:base=r[3]+r[6];break;case 1:base=r[3]+r[7];break;case 2:base=r[5]+r[6];uses_bp=1;break;case 3:base=r[5]+r[7];uses_bp=1;break;case 4:base=r[6];break;case 5:base=r[7];break;case 6:if(mod==0)base=fetch16();else{base=r[5];uses_bp=1;}break;case 7:base=r[3];break;}
 if(mod==1)base=(uint16_t)(base+(int8_t)fetch8());else if(mod==2)base=(uint16_t)(base+fetch16());
 uint16_t sg=has_seg_override?seg_override:(uses_bp?seg[2]:seg[3]);o.offset=base;o.address=phys(sg,base);return o;
}
static uint8_t read8o(struct operand o){return o.reg?get8(o.index):mem[o.address];}
static void write8o(struct operand o,uint8_t v){if(o.reg)set8(o.index,v);else mem[o.address]=v;}
static uint16_t read16o(struct operand o){return o.reg?r[o.index]:(uint16_t)(mem[o.address]|((uint16_t)mem[(o.address+1)&0xFFFFF]<<8));}
static void write16o(struct operand o,uint16_t v){if(o.reg)r[o.index]=v;else{mem[o.address]=v&255;mem[(o.address+1)&0xFFFFF]=v>>8;}}
#define FL_AF 0x0010u
static int parity_even(uint8_t v){v^=v>>4;v&=15;return ((0x6996u>>v)&1u)==0;}
static void set_szp8(uint8_t v){flags&=~(FL_ZF|FL_SF|FL_PF);if(!v)flags|=FL_ZF;if(v&0x80)flags|=FL_SF;if(parity_even(v))flags|=FL_PF;zero_flag=(v==0);}
static void set_szp16(uint16_t v){flags&=~(FL_ZF|FL_SF|FL_PF);if(!v)flags|=FL_ZF;if(v&0x8000)flags|=FL_SF;if(parity_even((uint8_t)v))flags|=FL_PF;zero_flag=(v==0);}
static void set_logic_flags(uint16_t v){flags&=~(FL_CF|FL_OF|FL_AF);set_szp16(v);}
static uint8_t alu8(unsigned op,uint8_t a,uint8_t b){
 uint16_t z=0;uint8_t v=a;uint16_t oldcf=flags&FL_CF;
 flags&=~(FL_CF|FL_OF|FL_AF);
 if(op==0||op==2){uint16_t c=(op==2)?!!oldcf:0;z=(uint16_t)a+b+c;v=(uint8_t)z;if(z>255)flags|=FL_CF;if((~(a^b)&(a^v)&0x80)!=0)flags|=FL_OF;if(((a^b^v)&0x10)!=0)flags|=FL_AF;}
 else if(op==5||op==7||op==3){uint16_t c=(op==3)?!!oldcf:0;z=(uint16_t)a-b-c;v=(uint8_t)z;if((uint16_t)a<(uint16_t)b+c)flags|=FL_CF;if(((a^b)&(a^v)&0x80)!=0)flags|=FL_OF;if(((a^b^v)&0x10)!=0)flags|=FL_AF;}
 else if(op==1)v=(uint8_t)(a|b);
 else if(op==4)v=(uint8_t)(a&b);
 else if(op==6)v=(uint8_t)(a^b);
 set_szp8(v);return v;
}
static uint16_t alu16(unsigned op,uint16_t a,uint16_t b){
 uint32_t z=0;uint16_t v=a;uint16_t oldcf=flags&FL_CF;flags&=~(FL_CF|FL_OF|FL_AF);
 if(op==0||op==2){uint32_t c=(op==2)?!!oldcf:0;z=(uint32_t)a+b+c;v=(uint16_t)z;if(z>0xFFFFu)flags|=FL_CF;if((~(a^b)&(a^v)&0x8000)!=0)flags|=FL_OF;if(((a^b^v)&0x10)!=0)flags|=FL_AF;}
 else if(op==5||op==7||op==3){uint32_t c=(op==3)?!!oldcf:0;z=(uint32_t)a-b-c;v=(uint16_t)z;if((uint32_t)a<(uint32_t)b+c)flags|=FL_CF;if(((a^b)&(a^v)&0x8000)!=0)flags|=FL_OF;if(((a^b^v)&0x10)!=0)flags|=FL_AF;}
 else if(op==1)v=(uint16_t)(a|b);
 else if(op==4)v=(uint16_t)(a&b);
 else if(op==6)v=(uint16_t)(a^b);
 set_szp16(v);return v;
}
static int condition(unsigned c){int cf=!!(flags&FL_CF),zf=!!(flags&FL_ZF),sf=!!(flags&FL_SF),of=!!(flags&FL_OF);switch(c){case 0:return of;case 1:return !of;case 2:return cf;case 3:return !cf;case 4:return zf;case 5:return !zf;case 6:return cf||zf;case 7:return !cf&&!zf;case 8:return sf;case 9:return !sf;case 10:return !!(flags&FL_PF);case 11:return !(flags&FL_PF);case 12:return sf!=of;case 13:return sf==of;case 14:return zf||(sf!=of);default:return !zf&&(sf==of);}}

static void dos_mem_init(uint16_t minimum,uint16_t initial){
 for(unsigned i=0;i<DOS_MEM_BLOCKS;i++)dos_mem_blocks[i].state=0;
 dos_main_paragraphs=initial;
 dos_main_minimum=minimum;
}
static uint16_t dos_mem_largest(void){uint16_t best=0;for(unsigned i=0;i<DOS_MEM_BLOCKS;i++)if(dos_mem_blocks[i].state==1&&dos_mem_blocks[i].paragraphs>best)best=dos_mem_blocks[i].paragraphs;return best;}
static void dos_mem_add_free(uint16_t segment,uint16_t paragraphs){
 if(!paragraphs)return;
 for(unsigned pass=0;pass<DOS_MEM_BLOCKS;pass++){
  int merged=0;
  for(unsigned i=0;i<DOS_MEM_BLOCKS;i++)if(dos_mem_blocks[i].state==1){
   uint32_t end=(uint32_t)dos_mem_blocks[i].segment+dos_mem_blocks[i].paragraphs;
   if(end==segment){dos_mem_blocks[i].paragraphs=(uint16_t)(dos_mem_blocks[i].paragraphs+paragraphs);segment=dos_mem_blocks[i].segment;paragraphs=dos_mem_blocks[i].paragraphs;merged=1;break;}
   if((uint32_t)segment+paragraphs==dos_mem_blocks[i].segment){dos_mem_blocks[i].segment=segment;dos_mem_blocks[i].paragraphs=(uint16_t)(dos_mem_blocks[i].paragraphs+paragraphs);merged=1;break;}
  }
  if(!merged)break;
 }
 for(unsigned i=0;i<DOS_MEM_BLOCKS;i++)if(!dos_mem_blocks[i].state){dos_mem_blocks[i].segment=segment;dos_mem_blocks[i].paragraphs=paragraphs;dos_mem_blocks[i].state=1;return;}
}
static int dos_mem_alloc(uint16_t paragraphs,uint16_t *segment){
 if(!paragraphs)return 0;
 for(unsigned i=0;i<DOS_MEM_BLOCKS;i++)if(dos_mem_blocks[i].state==1&&dos_mem_blocks[i].paragraphs>=paragraphs){
  *segment=dos_mem_blocks[i].segment;
  if(dos_mem_blocks[i].paragraphs==paragraphs)dos_mem_blocks[i].state=0;
  else{dos_mem_blocks[i].segment=(uint16_t)(dos_mem_blocks[i].segment+paragraphs);dos_mem_blocks[i].paragraphs=(uint16_t)(dos_mem_blocks[i].paragraphs-paragraphs);}
  for(unsigned j=0;j<DOS_MEM_BLOCKS;j++)if(!dos_mem_blocks[j].state){dos_mem_blocks[j].segment=*segment;dos_mem_blocks[j].paragraphs=paragraphs;dos_mem_blocks[j].state=2;return 1;}
  dos_mem_add_free(*segment,paragraphs);return 0;
 }
 return 0;
}
static int dos_mem_free(uint16_t segment){
 for(unsigned i=0;i<DOS_MEM_BLOCKS;i++)if(dos_mem_blocks[i].state==2&&dos_mem_blocks[i].segment==segment){uint16_t n=dos_mem_blocks[i].paragraphs;dos_mem_blocks[i].state=0;dos_mem_add_free(segment,n);return 1;}
 return 0;
}
static int dos_mem_resize(uint16_t segment,uint16_t paragraphs,uint16_t *largest){
 uint16_t *current=0;uint16_t minimum=0;int main=(segment==DOS_PSP_SEG);
 if(main){current=&dos_main_paragraphs;minimum=dos_main_minimum;}
 else for(unsigned i=0;i<DOS_MEM_BLOCKS;i++)if(dos_mem_blocks[i].state==2&&dos_mem_blocks[i].segment==segment){current=&dos_mem_blocks[i].paragraphs;break;}
 if(!current)return 0;
 if(paragraphs<minimum)return 0;
 if(paragraphs==*current)return 1;
 if(paragraphs<*current){uint16_t released=(uint16_t)(*current-paragraphs);*current=paragraphs;dos_mem_add_free((uint16_t)(segment+paragraphs),released);return 1;}
 uint16_t need=(uint16_t)(paragraphs-*current);uint16_t tail=(uint16_t)(segment+*current);
 for(unsigned i=0;i<DOS_MEM_BLOCKS;i++)if(dos_mem_blocks[i].state==1&&dos_mem_blocks[i].segment==tail&&dos_mem_blocks[i].paragraphs>=need){
  if(dos_mem_blocks[i].paragraphs==need)dos_mem_blocks[i].state=0;
  else{dos_mem_blocks[i].segment=(uint16_t)(dos_mem_blocks[i].segment+need);dos_mem_blocks[i].paragraphs=(uint16_t)(dos_mem_blocks[i].paragraphs-need);}
  *current=paragraphs;return 1;
 }
 if(largest){uint16_t adjacent=0;for(unsigned i=0;i<DOS_MEM_BLOCKS;i++)if(dos_mem_blocks[i].state==1&&dos_mem_blocks[i].segment==tail){adjacent=dos_mem_blocks[i].paragraphs;break;}*largest=(uint16_t)(*current+adjacent);}return 0;
}

static char dos_getchar(void){if(dos_pending_key>=0){char c=(char)dos_pending_key;dos_pending_key=-1;return c;}return keyboard_getchar();}
static int dos_peekchar(char *out){if(dos_pending_key<0){char c;if(!keyboard_try_getchar(&c))return 0;dos_pending_key=(uint8_t)c;}if(out)*out=(char)dos_pending_key;return 1;}
static void dos_flushkeys(void){char c;while(keyboard_try_getchar(&c)){}dos_pending_key=-1;}

static uint8_t dos_find_attr;
static int dos_find_result(int first,uint8_t attr){
 if(first)dos_find_attr=attr;else attr=dos_find_attr;
 uint32_t dta=phys(dos_dta_seg,dos_dta_off);
 struct fat32_user_entry e;
 for(;;){
  int found=first?fat32_find_first((const char *)&mem[phys(seg[3],r[2])],&e):fat32_find_next(&e);
  first=0;
  if(!found)return 0;
  if((e.attributes&0x06u)&&!(attr&0x06u))continue;
  if((e.attributes&0x10u)&&!(attr&0x10u))continue;
  if((e.attributes&0x01u)&&!(attr&0x01u))continue;
  for(uint32_t i=0;i<43;i++)mem[(dta+i)&0xFFFFFu]=0;
  mem[(dta+21)&0xFFFFFu]=(uint8_t)e.attributes;
  mem[(dta+26)&0xFFFFFu]=(uint8_t)e.size;
  mem[(dta+27)&0xFFFFFu]=(uint8_t)(e.size>>8);
  mem[(dta+28)&0xFFFFFu]=(uint8_t)(e.size>>16);
  mem[(dta+29)&0xFFFFFu]=(uint8_t)(e.size>>24);
  for(uint32_t i=0;i<13&&e.name[i];i++)mem[(dta+30+i)&0xFFFFFu]=(uint8_t)e.name[i];
  return 1;
 }
}

static uint8_t dos_key_scancode(char c){
 switch(c){
  case 'a':case 'A':return 0x1E;case 'b':case 'B':return 0x30;
  case 'c':case 'C':return 0x2E;case 'd':case 'D':return 0x20;
  case 'e':case 'E':return 0x12;case 'f':case 'F':return 0x21;
  case 'g':case 'G':return 0x22;case 'h':case 'H':return 0x23;
  case 'i':case 'I':return 0x17;case 'j':case 'J':return 0x24;
  case 'k':case 'K':return 0x25;case 'l':case 'L':return 0x26;
  case 'm':case 'M':return 0x32;case 'n':case 'N':return 0x31;
  case 'o':case 'O':return 0x18;case 'p':case 'P':return 0x19;
  case 'q':case 'Q':return 0x10;case 'r':case 'R':return 0x13;
  case 's':case 'S':return 0x1F;case 't':case 'T':return 0x14;
  case 'u':case 'U':return 0x16;case 'v':case 'V':return 0x2F;
  case 'w':case 'W':return 0x11;case 'x':case 'X':return 0x2D;
  case 'y':case 'Y':return 0x15;case 'z':case 'Z':return 0x2C;
  case '1':case '!':return 0x4F;case '2':case '@':return 0x50;
  case '3':case '#':return 0x51;case '4':case '$':return 0x4B;
  case '5':case '%':return 0x4C;case '6':case '^':return 0x4D;
  case '7':case '&':return 0x47;case '8':case '*':return 0x48;
  case '9':case '(':return 0x49;case '0':case ')':return 0x52;
  case '\r':case '\n':return 0x1C;case 27:return 0x01;
  case '\b':return 0x0E;case ' ':return 0x39;case '\t':return 0x0F;
  case '-':case '_':return 0x0C;case '=':case '+':return 0x0D;
  case '[':case '{':return 0x1A;case ']':case '}':return 0x1B;
  case ';':case ':':return 0x27;case '\'':case '"':return 0x28;
  case '`':case '~':return 0x29;case '\\':case '|':return 0x2B;
  case ',':case '<':return 0x33;case '.':case '>':return 0x34;
  case '/':case '?':return 0x35;
  default:return 0;
 }
}
static void dos_interrupt(uint8_t n){
 if(n==0x20){dos_exit_code=0;vga_dos_text_mode();finished=1;return;}
 if(n==0x11){r[0]=0x0021;return;} /* conservative equipment word: one floppy, math coprocessor absent */
 if(n==0x12){r[0]=640;return;} /* conventional memory in KiB */
 if(n==0x1A){uint8_t ah=get8(4);if(ah==0x00){uint32_t t=timer_get_bios_ticks();r[1]=(uint16_t)(t>>16);r[2]=(uint16_t)t;set8(0,0);dos_sync_bda_clock();}else if(ah==0x01){timer_set_bios_ticks(((uint32_t)r[1]<<16)|r[2]);dos_sync_bda_clock();}else failed=1;return;}
 if(n==0x10){
  uint8_t ah=get8(4),al=get8(0),row=0,col=0;
  if(ah==0x0E){vga_put((char)al);}
  else if(ah==0x00){
   if(al<=0x03||al==0x07){
    dos_video_mode=al;dos_video_columns=(al==0x00||al==0x01)?40:80;
    vga_dos_text_mode();vga_clear();vga_set_cursor(0,0);
   }
   else if(al==0x04||al==0x05){
    dos_video_mode=al;dos_video_palette=(uint8_t)(al==0x05?0x30:0x00);
    for(uint32_t i=0;i<0x4000u;i++)mem[0xB8000u+i]=0;
    vga_dos_graphics_begin(dos_video_mode,dos_video_palette);
    vga_dos_graphics_render(mem,dos_video_mode,dos_video_palette);
   }else failed=1;
  }
  else if(ah==0x0F){set8(0,dos_video_mode);set8(4,dos_video_columns);set8(1,0);}
  else if(ah==0x02){vga_set_cursor((uint8_t)(r[2]>>8),(uint8_t)r[2]);}
  else if(ah==0x03){vga_get_cursor(&row,&col);set8(1,6);set8(5,7);r[2]=(uint16_t)(((uint16_t)row<<8)|col);}
  else if(ah==0x06||ah==0x07){
   uint8_t top=(uint8_t)(r[1]>>8),left=(uint8_t)r[1],bottom=(uint8_t)(r[2]>>8),right=(uint8_t)r[2];
   vga_scroll_region(top,left,bottom,right,al,get8(7));
  }
  else if(ah==0x0C||ah==0x0D){
   if((dos_video_mode==0x04||dos_video_mode==0x05)&&r[1]<320u&&r[2]<200u){
    uint32_t y=r[2],x=r[1],a=0xB8000u+((y&1u)?0x2000u:0u)+(y>>1)*80u+(x>>2);
    unsigned shift=6u-((x&3u)*2u);
    if(ah==0x0C)mem[a]=(uint8_t)((mem[a]&~(3u<<shift))|((al&3u)<<shift));
    else set8(0,(uint8_t)((mem[a]>>shift)&3u));
   }else if(ah==0x0C||ah==0x0D)set8(0,0);
  }
  else if(ah==0x0B){if(get8(0)==0){dos_video_palette=(uint8_t)((dos_video_palette&0xF0u)|(get8(7)&0x0Fu));}else if(get8(0)==1){dos_video_palette=(uint8_t)((dos_video_palette&~0x10u)|((get8(7)&1u)<<4));}vga_dos_graphics_render(mem,dos_video_mode,dos_video_palette);}
  else if(ah==0x01){/* Cursor shape is not visible in graphics mode. */}
  else failed=1;
  return;
 }
 if(n==0x16){
  uint8_t ah=get8(4);
  if(ah==0x00||ah==0x10){
   char c=dos_getchar();r[0]=(uint16_t)(((uint16_t)dos_key_scancode(c)<<8)|(uint8_t)c);
   flags&=~FL_ZF;zero_flag=0;
  }else if(ah==0x01||ah==0x11){
   char c;if(dos_peekchar(&c)){r[0]=(uint16_t)(((uint16_t)dos_key_scancode(c)<<8)|(uint8_t)c);flags&=~FL_ZF;zero_flag=0;}
   else{flags|=FL_ZF;zero_flag=1;}
  }else if(ah==0x02||ah==0x12){
   set8(0,0); /* no shift/control/alt keys are currently tracked */
  }else if(ah==0x03){
   /* Keyboard typematic-rate setup: accepted as a harmless no-op. */
  }else if(ah==0x05){
   set8(0,1); /* no BIOS key-buffer insertion API */
  }else{
   /* Unknown BIOS keyboard extensions must not terminate the DOS guest. */
   r[0]=0;flags|=FL_ZF;zero_flag=1;
  }
  return;
 }
 if(n==0x21){
  uint8_t ah=get8(4);
  if(ah==0x0C){dos_flushkeys();ah=get8(0);set8(4,ah);}
  if(ah==0x09){uint32_t p=phys(seg[3],r[2]);uint32_t count=0;while(count<4096&&mem[p]!='$'){vga_put((char)mem[p]);p=(p+1)&0xFFFFFu;count++;}if(count>=4096)failed=1;}
  else if(ah==0x02){vga_put((char)get8(2));}
  else if(ah==0x01||ah==0x08||ah==0x07){char c=dos_getchar();set8(0,(uint8_t)c);if(ah==1)vga_put(c);}
  else if(ah==0x06){if(get8(2)==0xFF){char c;if(dos_peekchar(&c)){c=dos_getchar();set8(0,(uint8_t)c);flags&=~FL_ZF;}else{set8(0,0);flags|=FL_ZF;}}else vga_put((char)get8(2));}
  else if(ah==0x0B){char c;set8(0,dos_peekchar(&c)?0xFF:0);}
  else if(ah==0x0E){dos_current_drive=get8(2);set8(0,1);}
  else if(ah==0x19){set8(0,dos_current_drive);}
  else if(ah==0x0A){
   uint32_t p=phys(seg[3],r[2]);uint8_t max=mem[p],count=0,limit=max? (uint8_t)(max-1):0;
   while(count<limit){char c=keyboard_getchar();if(c=='\r'||c=='\n')break;if(c=='\b'){if(count){--count;vga_put('\b');vga_put(' ');vga_put('\b');}continue;}if(c>=32&&c<127){mem[phys(seg[3],(uint16_t)(r[2]+2+count))]=(uint8_t)c;++count;vga_put(c);}}
   mem[phys(seg[3],(uint16_t)(r[2]+1))]=count;mem[phys(seg[3],(uint16_t)(r[2]+2+count))]=13;vga_put('\n');
  }
  else if(ah==0x1A){dos_dta_seg=seg[3];dos_dta_off=r[2];}
  else if(ah==0x2F){seg[0]=dos_dta_seg;r[3]=dos_dta_off;}
  else if(ah==0x25){uint32_t v=(uint32_t)get8(0)*4u;mem[v]=r[2]&255;mem[v+1]=r[2]>>8;mem[v+2]=seg[3]&255;mem[v+3]=seg[3]>>8;}
  else if(ah==0x35){uint32_t v=(uint32_t)get8(0)*4u;seg[0]=(uint16_t)(mem[v+2]|((uint16_t)mem[v+3]<<8));r[3]=(uint16_t)(mem[v]|((uint16_t)mem[v+1]<<8));}
  else if(ah==0x30){set8(0,5);set8(4,0);set8(1,0);set8(5,0);}
  else if(ah==0x48){uint16_t allocated=0;if(dos_mem_alloc(r[3],&allocated)){r[0]=allocated;flags&=~FL_CF;}else{r[0]=8;r[3]=dos_mem_largest();flags|=FL_CF;}}
  else if(ah==0x49){if(dos_mem_free(seg[0]))flags&=~FL_CF;else{r[0]=9;flags|=FL_CF;}}
  else if(ah==0x4A){uint16_t largest=0;if(dos_mem_resize(seg[0],r[3],&largest))flags&=~FL_CF;else{r[0]=8;r[3]=largest;flags|=FL_CF;}}
  else if(ah==0x3D){
   char path[128];uint32_t p=phys(seg[3],r[2]),n=0;while(n<127&&mem[(p+n)&0xFFFFF]){path[n]=(char)mem[(p+n)&0xFFFFF];++n;}path[n]=0;
   int wrong_drive=dos_current_drive!=0;
   if(n>=2&&path[1]==':'&&path[0]!='A'&&path[0]!='a')wrong_drive=1;
   uint8_t access=(uint8_t)(get8(0)&3u);
   if(!n||wrong_drive||(access!=0u&&access!=2u)){r[0]=wrong_drive?15:5;flags|=FL_CF;}else{
    int slot=-1;for(unsigned i=0;i<DOS_HANDLE_COUNT;i++)if(!dos_handle_open[i]){slot=(int)i;break;}
    uint32_t sz=0;if(slot<0||!fat32_read_file(path,dos_handle_data[slot],DOS_HANDLE_SIZE,&sz)){r[0]=2;flags|=FL_CF;}else{dos_handle_open[slot]=1;dos_handle_size[slot]=sz;dos_handle_pos[slot]=0;r[0]=(uint16_t)(slot+5);flags&=~FL_CF;}
   }
  }
  else if(ah==0x3E){uint16_t h=r[3];if(h>=5&&h<5+DOS_HANDLE_COUNT&&dos_handle_open[h-5]){dos_handle_open[h-5]=0;flags&=~FL_CF;}else{r[0]=6;flags|=FL_CF;}}
  else if(ah==0x3F){uint16_t h=r[3];uint32_t dst=phys(seg[3],r[2]);if(h==0){uint32_t take=r[1];if(take>4096)take=4096;for(uint32_t i=0;i<take;i++){char c=keyboard_getchar();mem[(dst+i)&0xFFFFF]=(uint8_t)c;if(c=='\r'||c=='\n'){++i;take=i;break;}}r[0]=(uint16_t)take;flags&=~FL_CF;}else if(h>=5&&h<5+DOS_HANDLE_COUNT&&dos_handle_open[h-5]){unsigned k=h-5;uint32_t left=dos_handle_pos[k]<dos_handle_size[k]?dos_handle_size[k]-dos_handle_pos[k]:0u,take=r[1]<left?r[1]:left;for(uint32_t i=0;i<take;i++)mem[(dst+i)&0xFFFFF]=dos_handle_data[k][dos_handle_pos[k]+i];dos_handle_pos[k]+=take;r[0]=(uint16_t)take;flags&=~FL_CF;}else{r[0]=6;flags|=FL_CF;}}
  else if(ah==0x40){uint16_t h=r[3];uint32_t src=phys(seg[3],r[2]);if(h==1||h==2){for(uint32_t i=0;i<r[1];i++)vga_put((char)mem[(src+i)&0xFFFFF]);r[0]=r[1];flags&=~FL_CF;}else if(h>=5&&h<5+DOS_HANDLE_COUNT&&dos_handle_open[h-5]&&r[1]==0){r[0]=0;flags&=~FL_CF;}else{r[0]=5;flags|=FL_CF;}}
  else if(ah==0x42){uint16_t h=r[3];if(h>=5&&h<5+DOS_HANDLE_COUNT&&dos_handle_open[h-5]&&get8(0)<=2){unsigned k=h-5;int32_t off=(int32_t)(((uint32_t)r[1]<<16)|r[2]);int64_t base=get8(0)==0?0:get8(0)==1?(int64_t)dos_handle_pos[k]:(int64_t)dos_handle_size[k];int64_t pos=base+off;if(pos<0||pos>0x7FFFFFFFLL){r[0]=1;flags|=FL_CF;}else{dos_handle_pos[k]=(uint32_t)pos;r[0]=(uint16_t)pos;r[1]=(uint16_t)((uint32_t)pos>>16);flags&=~FL_CF;}}else{r[0]=6;flags|=FL_CF;}}
  else if(ah==0x4E){if(dos_find_result(1,(uint8_t)r[1]))flags&=~FL_CF;else{r[0]=18;flags|=FL_CF;}}
  else if(ah==0x4F){if(dos_find_result(0,0))flags&=~FL_CF;else{r[0]=18;flags|=FL_CF;}}
  else if(ah==0x4C){dos_exit_code=get8(0);vga_dos_text_mode();finished=1;}
  else if(ah==0x4D){set8(0,dos_exit_code);set8(4,0);}
  else if(ah==0xF0){uint32_t hz=r[3],ms=r[1];pc_speaker_beep(hz,ms);}
  else if(ah==0x4D){set8(0,0);}
  else failed=1;
 }else failed=1;
}
static int dos_upstream_interrupt(void *opaque,uint8_t vector,dbx8086_state *s)
{
 (void)opaque;
 switch(vector){case 0x10:case 0x11:case 0x12:case 0x16:case 0x1A:case 0x20:case 0x21:break;default:return 1;}
 r[0]=s->ax;r[1]=s->cx;r[2]=s->dx;r[3]=s->bx;
 r[4]=s->sp;r[5]=s->bp;r[6]=s->si;r[7]=s->di;
 seg[0]=s->es;seg[1]=s->cs;seg[2]=s->ss;seg[3]=s->ds;
 ip=s->ip;flags=s->flags;zero_flag=!!(flags&FL_ZF);
 dos_interrupt(vector);
 s->ax=r[0];s->cx=r[1];s->dx=r[2];s->bx=r[3];
 s->sp=r[4];s->bp=r[5];s->si=r[6];s->di=r[7];
 s->es=seg[0];s->cs=seg[1];s->ss=seg[2];s->ds=seg[3];
 s->ip=ip;s->flags=flags;s->halted=(uint8_t)(finished!=0);
 return failed?-1:0;
}

static void dos_diag_hex16(uint16_t v){static const char h[]="0123456789ABCDEF";for(int i=12;i>=0;i-=4)vga_put(h[(v>>i)&15]);}
static void dos_diag_hex8(uint8_t v){static const char h[]="0123456789ABCDEF";vga_put(h[v>>4]);vga_put(h[v&15]);}

static int run_loaded_upstream(uint32_t entry)
{
 dbx8086_state state={0};
 state.ax=r[0];state.cx=r[1];state.dx=r[2];state.bx=r[3];
 state.sp=r[4];state.bp=r[5];state.si=r[6];state.di=r[7];
 state.es=seg[0];state.cs=seg[1];state.ss=seg[2];state.ds=seg[3];
 state.ip=(uint16_t)entry;state.flags=flags;
 finished=failed=zero_flag=0;steps=0;dos_video_mode=3;dos_video_palette=0x30;dos_video_render_tick=0xFFFFFFFFu;dos_sync_bda_clock();
 if(dbx8086_init(mem,sizeof(mem))!=0||dbx8086_set_state(&state)!=0)return 0;
 for(uint32_t i=0;i<65536u;i++)dos_virtual_ports[i]=0;
 for(uint32_t i=0;i<32u;i++)dos_vga_crtc[i]=0;
 dos_vga_crtc_index=dos_vga_retrace=0;
 dbx8086_set_interrupt_handler(dos_upstream_interrupt,0);
 dbx8086_set_io_handlers(dos_io_read,dos_io_write,0);
 int result=-99;
 /* DOS games are interactive processes: do not terminate them after an
    arbitrary instruction quota. Run bounded slices forever until guest exit
    or a real CPU/runtime fault, allowing timer IRQs and keyboard input. */
 while(1){
  dos_sync_bda_clock();
  result=dbx8086_run(10000u);
  if(dbx8086_get_state(&state)!=0)break;
  steps=state.instructions;
  if(dos_video_mode==0x04||dos_video_mode==0x05){
   uint32_t now=timer_get_ticks();
   if(now!=dos_video_render_tick){vga_dos_graphics_render(mem,dos_video_mode,dos_video_palette);dos_video_render_tick=now;}
  }
  if(result==1&&state.halted){vga_dos_text_mode();return failed?0:1;}
  if(result<0||state.faulted)break;
 }
 vga_dos_text_mode();
 vga_print("\n[DOSBox-X 80186] STOP result=");dos_diag_hex16((uint16_t)result);
 vga_print(" CS:IP=");dos_diag_hex16(state.cs);vga_put(':');dos_diag_hex16(state.ip);
 vga_print(" INT=");dos_diag_hex8(state.last_interrupt);vga_print(" EXC=");dos_diag_hex8(state.last_exception);
 vga_print(" AX=");dos_diag_hex16(state.ax);vga_print(" BX=");dos_diag_hex16(state.bx);
 vga_print(" CX=");dos_diag_hex16(state.cx);vga_print(" DX=");dos_diag_hex16(state.dx);
 vga_print(" OPC=");
 for(unsigned k=0;k<6;k++){uint32_t a=(((uint32_t)state.cs<<4)+state.ip+k)&0xFFFFFu;dos_diag_hex8(mem[a]);vga_put(' ');}
 vga_print("\n");
 return 0;
}

static int execute_string(uint8_t op,uint8_t rep){
 unsigned width=(op&1)?2u:1u;uint32_t count=rep?r[1]:1u;
 if(rep&&count==0)return 1;
 while(count--){
  uint16_t si=r[6],di=r[7];uint16_t srcseg=has_seg_override?seg_override:seg[3];
  uint32_t src=phys(srcseg,si),dst=phys(seg[0],di);uint16_t a,b;
  switch(op){
   case 0xA4:case 0xA5:
    for(unsigned j=0;j<width;j++)mem[(dst+j)&0xFFFFF]=mem[(src+j)&0xFFFFF];
    r[6]=(uint16_t)(r[6]+((flags&0x0400)?-(int)width:(int)width));r[7]=(uint16_t)(r[7]+((flags&0x0400)?-(int)width:(int)width));break;
   case 0xA6:case 0xA7:
    a=width==1?mem[src]: (uint16_t)(mem[src]|((uint16_t)mem[(src+1)&0xFFFFF]<<8));
    b=width==1?mem[dst]: (uint16_t)(mem[dst]|((uint16_t)mem[(dst+1)&0xFFFFF]<<8));
    if(width==1)(void)alu8(7,(uint8_t)a,(uint8_t)b);else (void)alu16(7,a,b);
    r[6]=(uint16_t)(r[6]+((flags&0x0400)?-(int)width:(int)width));r[7]=(uint16_t)(r[7]+((flags&0x0400)?-(int)width:(int)width));break;
   case 0xAA:case 0xAB:
    if(width==1)mem[dst]=get8(0);else{mem[dst]=r[0]&255;mem[(dst+1)&0xFFFFF]=r[0]>>8;}
    r[7]=(uint16_t)(r[7]+((flags&0x0400)?-(int)width:(int)width));break;
   case 0xAC:case 0xAD:
    if(width==1)set8(0,mem[src]);else r[0]=(uint16_t)(mem[src]|((uint16_t)mem[(src+1)&0xFFFFF]<<8));
    r[6]=(uint16_t)(r[6]+((flags&0x0400)?-(int)width:(int)width));break;
   case 0xAE:case 0xAF:
    if(width==1)(void)alu8(7,get8(0),mem[dst]);else{b=(uint16_t)(mem[dst]|((uint16_t)mem[(dst+1)&0xFFFFF]<<8));(void)alu16(7,r[0],b);}
    r[7]=(uint16_t)(r[7]+((flags&0x0400)?-(int)width:(int)width));break;
   default:return 0;
  }
  if(rep){r[1]=(uint16_t)(r[1]-1);if((op==0xA6||op==0xA7||op==0xAE||op==0xAF)&&((rep==0xF3&&!(flags&FL_ZF))||(rep==0xF2&&(flags&FL_ZF))))break;}
 }
 return 1;
}

static int execute_one(void){
 has_seg_override=0;uint8_t rep=0,op=fetch8();for(unsigned prefixes=0;prefixes<8;prefixes++){if(op==0x26||op==0x2E||op==0x36||op==0x3E){has_seg_override=1;seg_override=op==0x26?seg[0]:op==0x2E?seg[1]:op==0x36?seg[2]:seg[3];op=fetch8();continue;}if(op==0xF2||op==0xF3){rep=op;op=fetch8();continue;}if(op==0xF0){op=fetch8();continue;}break;}if(failed)return 0;
 if(op>=0x70&&op<=0x7F){int8_t d=(int8_t)fetch8();if(condition(op&15))ip=(uint16_t)(ip+d);return 1;}
 if(op>=0xB0&&op<=0xB7){set8(op-0xB0,fetch8());return 1;}
 if(op>=0xB8&&op<=0xBF){r[op-0xB8]=fetch16();return 1;}
 if(op>=0x40&&op<=0x47){
  unsigned n=op-0x40;uint16_t old=r[n],v=(uint16_t)(old+1);
  uint16_t cf=flags&FL_CF;flags&=~(FL_OF|FL_AF);if(old==0x7FFF)flags|=FL_OF;if((old&15)==15)flags|=FL_AF;
  r[n]=v;set_szp16(v);flags=(flags&~FL_CF)|cf;return 1;
 }
 if(op>=0x48&&op<=0x4F){
  unsigned n=op-0x48;uint16_t old=r[n],v=(uint16_t)(old-1);
  uint16_t cf=flags&FL_CF;flags&=~(FL_OF|FL_AF);if(old==0x8000)flags|=FL_OF;if((old&15)==0)flags|=FL_AF;
  r[n]=v;set_szp16(v);flags=(flags&~FL_CF)|cf;return 1;
 }
 if(op>=0x50&&op<=0x57){push(r[op-0x50]);return 1;}
 if(op>=0x58&&op<=0x5F){r[op-0x58]=pop();return 1;}
 if(op==0x60){uint16_t oldsp=r[4];push(r[0]);push(r[1]);push(r[2]);push(r[3]);push(oldsp);push(r[5]);push(r[6]);push(r[7]);return 1;}
 if(op==0x61){r[7]=pop();r[6]=pop();r[5]=pop();(void)pop();r[3]=pop();r[2]=pop();r[1]=pop();r[0]=pop();return 1;}
 if(op==0x68){push(fetch16());return 1;}
 if(op==0x6A){push((uint16_t)(int16_t)(int8_t)fetch8());return 1;}
 if(op==0x69||op==0x6B){uint8_t m=fetch8();struct operand o=decode_rm(m);int32_t a=(int16_t)read16o(o),b=op==0x69?(int16_t)fetch16():(int8_t)fetch8(),z=a*b;unsigned dst=(m>>3)&7;r[dst]=(uint16_t)z;flags&=~(FL_CF|FL_OF);if(z>32767||z< -32768)flags|=FL_CF|FL_OF;return 1;}
 switch(op){
 case 0x90:return 1;
 case 0xA4:case 0xA5:case 0xA6:case 0xA7:case 0xAA:case 0xAB:case 0xAC:case 0xAD:case 0xAE:case 0xAF:return execute_string(op,rep);
 case 0x91:case 0x92:case 0x93:case 0x94:case 0x95:case 0x96:case 0x97:{uint16_t t=r[0];r[0]=r[op-0x90];r[op-0x90]=t;return 1;}
 case 0x98:r[0]=(uint16_t)(int16_t)(int8_t)get8(0);return 1;
 case 0x99:r[2]=(r[0]&0x8000)?0xFFFF:0;return 1;
 case 0x9E:flags=(uint16_t)((flags&0xFF00u)|(get8(5)&0xD5u)|2u);return 1;
 case 0x9F:set8(5,(uint8_t)(flags&0xD5u));return 1;
 case 0x8F:{uint8_t m=fetch8();struct operand o=decode_rm(m);if(((m>>3)&7)!=0){failed=1;return 0;}write16o(o,pop());return 1;}
 case 0xC4:case 0xC5:{uint8_t m=fetch8();struct operand o=decode_rm(m);if(o.reg){failed=1;return 0;}unsigned reg=(m>>3)&7;uint16_t off=read16o(o),sg=(uint16_t)(mem[(o.address+2)&0xFFFFF]|((uint16_t)mem[(o.address+3)&0xFFFFF]<<8));r[reg]=off;if(op==0xC4)seg[0]=sg;else seg[3]=sg;return 1;}
 case 0x86:case 0x87:{uint8_t m=fetch8();struct operand o=decode_rm(m);unsigned g=(m>>3)&7;if(op==0x86){uint8_t a=read8o(o),b=get8(g);write8o(o,b);set8(g,a);}else{uint16_t a=read16o(o),b=r[g];write16o(o,b);r[g]=a;}return 1;}
 case 0x8C:case 0x8E:{uint8_t m=fetch8();struct operand o=decode_rm(m);unsigned sr=(m>>3)&3;if(op==0x8C)write16o(o,seg[sr]);else{uint16_t v=read16o(o);if(sr==1||sr==2){failed=1;return 0;}seg[sr]=v;}return 1;}
 case 0x8D:{uint8_t m=fetch8();struct operand o=decode_rm(m);if(o.reg){failed=1;return 0;}r[(m>>3)&7]=o.offset;return 1;}
 case 0x88:case 0x8A:case 0x89:case 0x8B:{uint8_t m=fetch8();struct operand o=decode_rm(m);unsigned reg=(m>>3)&7;if(op==0x88)write8o(o,get8(reg));else if(op==0x8A)set8(reg,read8o(o));else if(op==0x89)write16o(o,r[reg]);else r[reg]=read16o(o);return 1;}
 case 0x00:case 0x01:case 0x02:case 0x03:case 0x08:case 0x09:case 0x0A:case 0x0B:case 0x10:case 0x11:case 0x12:case 0x13:case 0x18:case 0x19:case 0x1A:case 0x1B:case 0x20:case 0x21:case 0x22:case 0x23:case 0x28:case 0x29:case 0x2A:case 0x2B:case 0x30:case 0x31:case 0x32:case 0x33:case 0x38:case 0x39:case 0x3A:case 0x3B:{uint8_t m=fetch8();struct operand o=decode_rm(m);unsigned reg=(m>>3)&7,operation=(op>>3)&7;int byte=(op&1)==0,dir=(op&2)!=0,cmp=(operation==7);if(byte){uint8_t a=dir?get8(reg):read8o(o),b=dir?read8o(o):get8(reg),v=alu8(operation,a,b);if(!cmp){if(dir)set8(reg,v);else write8o(o,v);}}else{uint16_t a=dir?r[reg]:read16o(o),b=dir?read16o(o):r[reg],v=alu16(operation,a,b);if(!cmp){if(dir)r[reg]=v;else write16o(o,v);}}return 1;}
 case 0x84:case 0x85:{uint8_t m=fetch8();struct operand o=decode_rm(m);unsigned reg=(m>>3)&7;uint16_t v=op==0x84?(uint16_t)(read8o(o)&get8(reg)):(uint16_t)(read16o(o)&r[reg]);set_logic_flags(v);return 1;}
 case 0xC6:case 0xC7:{uint8_t m=fetch8();struct operand o=decode_rm(m);if(((m>>3)&7)!=0){failed=1;return 0;}if(op==0xC6)write8o(o,fetch8());else write16o(o,fetch16());return 1;}
 case 0x80:case 0x81:case 0x83:{uint8_t m=fetch8();struct operand o=decode_rm(m);unsigned sub=(m>>3)&7;if(op==0x80){uint8_t a=read8o(o),b=fetch8(),v=alu8(sub,a,b);if(sub!=7)write8o(o,v);}else{uint16_t a=read16o(o),b=op==0x83?(uint16_t)(int16_t)(int8_t)fetch8():fetch16(),v=alu16(sub,a,b);if(sub!=7)write16o(o,v);}return 1;}
 case 0x05:case 0x15:case 0x1D:case 0x2D:case 0x3D:case 0x0D:case 0x25:case 0x35:{
  uint16_t b=fetch16(),v;
  if(op==0x05||op==0x15||op==0x1D||op==0x2D||op==0x3D)v=alu16(op==0x05?0u:op==0x15?2u:op==0x1D?3u:7u,r[0],b);
  else {v=op==0x0D?(uint16_t)(r[0]|b):op==0x25?(uint16_t)(r[0]&b):(uint16_t)(r[0]^b);set_logic_flags(v);}
  if(op!=0x3D&&op!=0x25&&op!=0x35)r[0]=v;else if(op==0x25||op==0x35)r[0]=v;
  return 1;
 }
 case 0x04:case 0x14:case 0x1C:case 0x2C:case 0x3C:case 0x0C:case 0x24:case 0x34:{
  uint8_t b=fetch8(),v;
  if(op==0x04||op==0x14||op==0x1C||op==0x2C||op==0x3C)v=alu8(op==0x04?0u:op==0x14?2u:op==0x1C?3u:7u,get8(0),b);
  else {v=op==0x0C?(uint8_t)(get8(0)|b):op==0x24?(uint8_t)(get8(0)&b):(uint8_t)(get8(0)^b);flags&=~(FL_CF|FL_OF|FL_AF);set_szp8(v);}
  if(op!=0x3C)set8(0,v);
  return 1;
 }
 case 0x27:{uint8_t al=get8(0),old=al;uint16_t oldcf=flags&FL_CF,oldaf=flags&FL_AF;flags&=~(FL_CF|FL_AF);if((al&15)>9||oldaf){al=(uint8_t)(al+6);flags|=FL_AF;}if(old>0x99||oldcf){al=(uint8_t)(al+0x60);flags|=FL_CF;}set8(0,al);set_szp8(al);return 1;}
 case 0x2F:{uint8_t al=get8(0),old=al;uint16_t oldcf=flags&FL_CF,oldaf=flags&FL_AF;flags&=~(FL_CF|FL_AF);if((al&15)>9||oldaf){al=(uint8_t)(al-6);flags|=FL_AF;}if(old>0x99||oldcf){al=(uint8_t)(al-0x60);flags|=FL_CF;}set8(0,al);set_szp8(al);return 1;}
 case 0x37:if((get8(0)&15)>9||(flags&FL_AF)){r[0]=(uint16_t)(r[0]+0x0106);flags|=FL_AF|FL_CF;}else flags&=~(FL_AF|FL_CF);set8(0,(uint8_t)(get8(0)&15));return 1;
 case 0x3F:if((get8(0)&15)>9||(flags&FL_AF)){r[0]=(uint16_t)(r[0]-0x0106);flags|=FL_AF|FL_CF;}else flags&=~(FL_AF|FL_CF);set8(0,(uint8_t)(get8(0)&15));return 1;
 case 0xF8:flags&=~FL_CF;return 1;case 0xF9:flags|=FL_CF;return 1;case 0xF5:flags^=FL_CF;return 1;
 case 0xFE:case 0xFF:{uint8_t m=fetch8();struct operand o=decode_rm(m);unsigned sub=(m>>3)&7;if(op==0xFE){if(sub>1){failed=1;return 0;}uint8_t old=read8o(o),v=(uint8_t)(old+(sub?255:1));uint16_t cf=flags&FL_CF;flags&=~(FL_OF|FL_AF);if((!sub&&old==0x7F)||(sub&&old==0x80))flags|=FL_OF;if((!sub&&(old&15)==15)||(sub&&(old&15)==0))flags|=FL_AF;set_szp8(v);flags=(flags&~FL_CF)|cf;write8o(o,v);return 1;}if(sub<=1){uint16_t old=read16o(o),v=(uint16_t)(old+(sub?0xFFFFu:1u)),cf=flags&FL_CF;flags&=~(FL_OF|FL_AF);if((!sub&&old==0x7FFF)||(sub&&old==0x8000))flags|=FL_OF;if((!sub&&(old&15)==15)||(sub&&(old&15)==0))flags|=FL_AF;set_szp16(v);flags=(flags&~FL_CF)|cf;write16o(o,v);return 1;}if(sub==6){push(read16o(o));return 1;}if(sub==2){uint16_t t=read16o(o);push(ip);ip=t;return 1;}if(sub==3||sub==5){if(o.reg){failed=1;return 0;}uint16_t off=read16o(o),sg=(uint16_t)(mem[(o.address+2)&0xFFFFF]|((uint16_t)mem[(o.address+3)&0xFFFFF]<<8));if(sub==3){push(seg[1]);push(ip);}seg[1]=sg;ip=off;return 1;}if(sub==4){ip=read16o(o);return 1;}failed=1;return 0;}
 case 0xF6:case 0xF7:{uint8_t m=fetch8();struct operand o=decode_rm(m);unsigned sub=(m>>3)&7;if(op==0xF6){uint8_t a=read8o(o);if(sub==0){uint8_t v=(uint8_t)(a&fetch8());flags&=~(FL_CF|FL_OF|FL_AF);set_szp8(v);return 1;}if(sub==2){write8o(o,(uint8_t)~a);return 1;}if(sub==3){uint8_t v=(uint8_t)(0-a);flags&=~(FL_CF|FL_OF|FL_AF);if(a)flags|=FL_CF;if(a==0x80)flags|=FL_OF;if((a&15)!=0)flags|=FL_AF;set_szp8(v);write8o(o,v);return 1;}if(sub==4){uint16_t z=(uint16_t)get8(0)*a;r[0]=z;flags&=~(FL_CF|FL_OF);if(get8(4))flags|=FL_CF|FL_OF;return 1;}if(sub==5){int16_t z=(int16_t)(int8_t)get8(0)*(int16_t)(int8_t)a;r[0]=(uint16_t)z;flags&=~(FL_CF|FL_OF);if(z>127||z< -128)flags|=FL_CF|FL_OF;return 1;}if(sub==6){if(!a){failed=1;return 0;}uint16_t dividend=r[0],q=dividend/a,rem=dividend%a;if(q>255){failed=1;return 0;}set8(0,(uint8_t)q);set8(4,(uint8_t)rem);return 1;}if(sub==7){int16_t dividend=(int16_t)r[0],divisor=(int8_t)a;if(!divisor){failed=1;return 0;}int32_t q=dividend/divisor,rem=dividend%divisor;if(q< -128||q>127){failed=1;return 0;}set8(0,(uint8_t)q);set8(4,(uint8_t)rem);return 1;}}else{uint16_t a=read16o(o);if(sub==0){uint16_t v=(uint16_t)(a&fetch16());set_logic_flags(v);return 1;}if(sub==2){write16o(o,(uint16_t)~a);return 1;}if(sub==3){uint16_t v=(uint16_t)(0-a);flags&=~(FL_CF|FL_OF|FL_AF);if(a)flags|=FL_CF;if(a==0x8000)flags|=FL_OF;if((a&15)!=0)flags|=FL_AF;set_szp16(v);write16o(o,v);return 1;}if(sub==4){uint32_t z=(uint32_t)r[0]*a;r[0]=(uint16_t)z;r[2]=(uint16_t)(z>>16);flags&=~(FL_CF|FL_OF);if(r[2])flags|=FL_CF|FL_OF;return 1;}if(sub==5){int32_t z=(int32_t)(int16_t)r[0]*(int32_t)(int16_t)a;r[0]=(uint16_t)z;r[2]=(uint16_t)((uint32_t)z>>16);flags&=~(FL_CF|FL_OF);if(z>32767||z< -32768)flags|=FL_CF|FL_OF;return 1;}if(sub==6){uint32_t dividend=((uint32_t)r[2]<<16)|r[0];if(!a){failed=1;return 0;}uint32_t q=dividend/a,rem=dividend%a;if(q>65535){failed=1;return 0;}r[0]=(uint16_t)q;r[2]=(uint16_t)rem;return 1;}if(sub==7){int32_t dividend=(int32_t)(((uint32_t)r[2]<<16)|r[0]);int16_t divisor=(int16_t)a;if(!divisor){failed=1;return 0;}if(dividend==(-2147483647-1)&&divisor==-1){failed=1;return 0;}int32_t q=dividend/divisor,rem=dividend%divisor;if(q< -32768||q>32767){failed=1;return 0;}r[0]=(uint16_t)q;r[2]=(uint16_t)rem;return 1;}}failed=1;return 0;}
 case 0xD0:case 0xD1:case 0xD2:case 0xD3:case 0xC0:case 0xC1:{uint8_t m=fetch8();struct operand o=decode_rm(m);unsigned sub=(m>>3)&7;int byte=(op==0xD0||op==0xD2||op==0xC0);unsigned count=(op==0xD0||op==0xD1)?1:((op==0xD2||op==0xD3)?(r[1]&31):(fetch8()&31));uint16_t v=byte?read8o(o):read16o(o);unsigned bits=byte?8:16;if(!count)return 1;uint16_t original=v;while(count--){uint16_t msb=(uint16_t)(1u<<(bits-1));if(sub==0){uint16_t top=(v&msb)?1u:0u;v=(uint16_t)(((v<<1)|top)&(bits==8?0xFFu:0xFFFFu));flags=(flags&~FL_CF)|(top?FL_CF:0);}else if(sub==1){uint16_t low=v&1u;v=(uint16_t)((v>>1)|(low?msb:0));flags=(flags&~FL_CF)|(low?FL_CF:0);}else if(sub==2){uint16_t oldcf=!!(flags&FL_CF),top=(v&msb)?1u:0u;v=(uint16_t)(((v<<1)|oldcf)&(bits==8?0xFFu:0xFFFFu));flags=(flags&~FL_CF)|(top?FL_CF:0);}else if(sub==3){uint16_t oldcf=!!(flags&FL_CF),low=v&1u;v=(uint16_t)((v>>1)|(oldcf?msb:0));flags=(flags&~FL_CF)|(low?FL_CF:0);}else if(sub==4||sub==6){flags=(flags&~FL_CF)|((v&msb)?FL_CF:0);v=(uint16_t)((v<<1)&(bits==8?0xFFu:0xFFFFu));}else if(sub==5){flags=(flags&~FL_CF)|((v&1)?FL_CF:0);v>>=1;}else if(sub==7){flags=(flags&~FL_CF)|((v&1)?FL_CF:0);v=(uint16_t)((int16_t)(byte?(int8_t)v:(int16_t)v)>>1);}else{failed=1;return 0;}}if(sub>=4){if(byte)set_szp8((uint8_t)v);else set_szp16(v);}if(byte)write8o(o,(uint8_t)v);else write16o(o,v);if(sub>=4&&((op==0xD0)||(op==0xD1)||(op==0xC0)||(op==0xC1))){if(sub==4||sub==6){flags&=~FL_OF;if(((v>>(bits-1))&1u)^!!(flags&FL_CF))flags|=FL_OF;}else if(sub==5){flags&=~FL_OF;if(original&((uint16_t)1u<<(bits-1)))flags|=FL_OF;}else if(sub==7)flags&=~FL_OF;}return 1;}

 case 0x0E:push(seg[1]);return 1; /* PUSH CS */
 case 0x16:push(seg[2]);return 1; /* PUSH SS */
 case 0x17:seg[2]=pop();return 1; /* POP SS */
 case 0x1E:push(seg[3]);return 1; /* PUSH DS */
 case 0x1F:seg[3]=pop();return 1; /* POP DS */
 case 0x06:push(seg[0]);return 1;
 case 0x07:seg[0]=pop();return 1;
 case 0xCD:{uint8_t n=fetch8();if(n==0x10||n==0x11||n==0x12||n==0x16||n==0x1A||n==0x20||n==0x21){dos_interrupt(n);}else{uint32_t v=(uint32_t)n*4u;uint16_t off=(uint16_t)(mem[v]|((uint16_t)mem[v+1]<<8)),sg=(uint16_t)(mem[v+2]|((uint16_t)mem[v+3]<<8));if(!off&&!sg){failed=1;return 0;}push(flags);push(seg[1]);push(ip);flags&=~0x0300u;seg[1]=sg;ip=off;}return 1;}
 case 0x9C:push(flags);return 1;
 case 0x9D:flags=pop();return 1;
 case 0xFA:case 0xFB:return 1;
 case 0xFC:flags&=~0x0400u;return 1;case 0xFD:flags|=0x0400u;return 1;
 case 0xD4:{uint8_t base=fetch8();if(!base){failed=1;return 0;}uint8_t al=get8(0);set8(4,(uint8_t)(al/base));set8(0,(uint8_t)(al%base));set_szp8(get8(0));return 1;}
 case 0xD5:{uint8_t base=fetch8();uint8_t al=(uint8_t)(get8(0)+get8(4)*base);set8(0,al);set8(4,0);set_szp8(al);return 1;}
 case 0xD7:{uint16_t off=(uint16_t)(r[3]+get8(0));uint16_t sg=has_seg_override?seg_override:seg[3];set8(0,mem[phys(sg,off)]);return 1;}
 case 0xA8:{uint8_t v=(uint8_t)(get8(0)&fetch8());flags&=~(FL_CF|FL_OF|FL_AF);set_szp8(v);return 1;}
 case 0xA9:{uint16_t v=(uint16_t)(r[0]&fetch16());set_logic_flags(v);return 1;}
 case 0x9A:{uint16_t off=fetch16(),sg=fetch16();push(seg[1]);push(ip);seg[1]=sg;ip=off;return 1;}
 case 0xE8:{int16_t d=(int16_t)fetch16();push(ip);ip=(uint16_t)(ip+d);return 1;}
 case 0xE0:case 0xE1:case 0xE2:{int8_t d=(int8_t)fetch8();r[1]--;if(r[1]&&(op==0xE2||(op==0xE1?(flags&FL_ZF):!(flags&FL_ZF))))ip=(uint16_t)(ip+d);return 1;}
 case 0xE3:{int8_t d=(int8_t)fetch8();if(!r[1])ip=(uint16_t)(ip+d);return 1;}
 case 0xC8:{uint16_t allocation=fetch16();uint8_t level=(uint8_t)(fetch8()&31);push(r[5]);uint16_t frame=r[4];for(unsigned i=1;i<level;i++){r[5]=(uint16_t)(r[5]-2);push((uint16_t)(mem[phys(seg[2],r[5])]|((uint16_t)mem[phys(seg[2],(uint16_t)(r[5]+1))]<<8)));}if(level)push(frame);r[5]=frame;r[4]=(uint16_t)(r[4]-allocation);return 1;}
 case 0xC9:r[4]=r[5];r[5]=pop();return 1;
 case 0xE9:{int16_t d=(int16_t)fetch16();ip=(uint16_t)(ip+d);return 1;}
 case 0xEB:{int8_t d=(int8_t)fetch8();ip=(uint32_t)((int32_t)ip+d);return 1;}
 
 case 0xC3:ip=pop();return 1;
 case 0xCB:ip=pop();seg[1]=pop();return 1;
 case 0xCF:ip=pop();seg[1]=pop();flags=pop();return 1;
 case 0xCC:failed=1;return 0;
 case 0xCE:if(flags&FL_OF){failed=1;return 0;}return 1;
 case 0xCA:{uint16_t n=fetch16();ip=pop();seg[1]=pop();r[4]=(uint16_t)(r[4]+n);return 1;}
 case 0xC2:{uint16_t n=fetch16();ip=pop();r[4]=(uint16_t)(r[4]+n);return 1;}
 case 0x74:{int8_t d=(int8_t)fetch8();if(flags&FL_ZF)ip=(uint16_t)(ip+d);return 1;}
 case 0x75:{int8_t d=(int8_t)fetch8();if(!(flags&FL_ZF))ip=(uint16_t)(ip+d);return 1;}
 case 0xA0:{uint16_t a=fetch16();set8(0,mem[phys(has_seg_override?seg_override:seg[3],a)]);return 1;}
 case 0xA1:{uint16_t a=fetch16();uint16_t sg=has_seg_override?seg_override:seg[3];r[0]=(uint16_t)(mem[phys(sg,a)]|((uint16_t)mem[phys(sg,(uint16_t)(a+1))]<<8));return 1;}
 case 0xA2:{uint16_t a=fetch16();mem[phys(has_seg_override?seg_override:seg[3],a)]=get8(0);return 1;}
 case 0xA3:{uint16_t a=fetch16();uint16_t sg=has_seg_override?seg_override:seg[3];mem[phys(sg,a)]=r[0]&255;mem[phys(sg,(uint16_t)(a+1))]=r[0]>>8;return 1;}
 case 0xF4:finished=1;return 1;
 default:failed=1;return 0;
 }
}
static void init_psp(uint16_t psp_seg,const char *args){
 uint32_t p=phys(psp_seg,0);
 for(uint32_t i=0;i<256;i++)mem[p+i]=0;
 mem[p]=0xCD;mem[p+1]=0x20;
 mem[p+5]=0xCD;mem[p+6]=0x21;mem[p+7]=0xC3; /* near CALL 5 DOS entry shim */
 mem[p+0x16]=(uint8_t)psp_seg;mem[p+0x17]=(uint8_t)(psp_seg>>8);
 mem[p+0x2C]=0;mem[p+0x2D]=0; /* no inherited environment block */
 for(unsigned i=0;i<20;i++)mem[p+0x18+i]=(uint8_t)i;
 mem[p+0x32]=20;mem[p+0x33]=0;mem[p+0x34]=0x18;mem[p+0x35]=0;mem[p+0x36]=(uint8_t)psp_seg;mem[p+0x37]=(uint8_t)(psp_seg>>8);
 mem[p+0x38]=0xFF;mem[p+0x39]=0xFF;mem[p+0x3A]=0xFF;mem[p+0x3B]=0xFF;
 mem[p+0x50]=0xCD;mem[p+0x51]=0x21;mem[p+0x52]=0xCB; /* INT 21h / RETF entry */
 uint32_t n=0;if(args&&args[0]){mem[p+0x81]=' ';n=1;while(args[n-1]&&n<126){mem[p+0x81+n]=(uint8_t)args[n-1];++n;}}
 mem[p+0x80]=(uint8_t)n;mem[p+0x81+n]=0x0D;
}

static int run_loaded(uint32_t entry)
{
 if(dos_use_upstream)return run_loaded_upstream(entry);
 ip=(uint16_t)entry;steps=0;finished=failed=zero_flag=0;
 while(!finished&&!failed&&steps++<DOS_BUDGET)execute_one();
 if(steps>=DOS_BUDGET)failed=1;
 if(failed){vga_print("\n[DOS] Unsupported opcode, invalid memory access, or instruction limit reached.\n");return 0;}
 return 1;
}
int dos_run_com_args(const char *name,const char *args){
 uint32_t size=0;
 if(!fat32_read_file(name,dos_file,DOS_FILE_LIMIT,&size)||!size||size>0xFF00u)return 0;
 for(uint32_t i=0;i<DOS_MEM_SIZE;i++)mem[i]=0;
 if(dbx_guest_memory_init(&dosbox_guest_memory,mem,sizeof(mem))!=0)return 0;
 init_psp(DOS_PSP_SEG,args);
 for(uint32_t i=0;i<size;i++)mem[phys(DOS_PSP_SEG,COM_LOAD+i)]=dos_file[i];
 for(unsigned i=0;i<8;i++)r[i]=0;
 for(unsigned i=0;i<DOS_HANDLE_COUNT;i++){dos_handle_open[i]=0;dos_handle_size[i]=dos_handle_pos[i]=0;}
 dos_dta_seg=DOS_PSP_SEG;dos_dta_off=0x80;flags=2;dos_exit_code=0;dos_pending_key=-1;dos_current_drive=0;dos_mem_init(0x1000u,0x9000u);
 for(unsigned i=0;i<4;i++)seg[i]=DOS_PSP_SEG;
 seg[1]=DOS_PSP_SEG;seg[2]=DOS_PSP_SEG;seg[3]=DOS_PSP_SEG;r[4]=0xFFFE;
 return run_loaded(COM_LOAD);
}
int dos_run_com(const char *name){return dos_run_com_args(name,"");}

static uint16_t mz16(const uint8_t *p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
int dos_run_exe_args(const char *name,const char *args){
 uint32_t size=0;if(!fat32_read_file(name,dos_file,sizeof(dos_file),&size)||size<28||mz16(dos_file)!=0x5A4D)return 0;
 uint16_t last=mz16(dos_file+2),pages=mz16(dos_file+4),relocs=mz16(dos_file+6),minalloc=mz16(dos_file+10),maxalloc=mz16(dos_file+12),ss=mz16(dos_file+14),sp=mz16(dos_file+16),ip0=mz16(dos_file+20),cs=mz16(dos_file+22),reloff=mz16(dos_file+24),hp=mz16(dos_file+8);
 if(!pages||hp<2||(uint32_t)hp*16u>size||(relocs&&(uint32_t)reloff+(uint32_t)relocs*4u>size))return 0;
 uint32_t declared=(uint32_t)pages*512u-(last?512u-last:0u),header=(uint32_t)hp*16u;
 if(declared>size||declared<header||declared-header>DOS_FILE_LIMIT-0x100u)return 0;
 if(relocs&&((uint32_t)reloff<28u||(uint32_t)reloff+(uint32_t)relocs*4u>header))return 0;
 uint32_t image_size=declared-header;
 uint32_t image_end=(uint32_t)(DOS_LOAD_SEG-DOS_PSP_SEG)*16u+image_size;
 uint32_t stack_end=(uint32_t)(DOS_LOAD_SEG+ss-DOS_PSP_SEG)*16u+sp;
 uint32_t minimum=(image_end>stack_end?image_end:stack_end);minimum=(minimum+15u)/16u;
 uint32_t image_paragraphs=0x10u+(image_size+15u)/16u;
 uint32_t min_required=minimum>image_paragraphs+minalloc?minimum:image_paragraphs+minalloc;
 uint32_t max_allowed=maxalloc==0xFFFFu?0x9000u:image_paragraphs+maxalloc;
 if((uint32_t)cs*16u+ip0>=image_size||phys(DOS_LOAD_SEG,0)+image_size>DOS_CONVENTIONAL_END||minimum>0x9000u||min_required>max_allowed||min_required>0x9000u)return 0;
 uint16_t initial=(uint16_t)(max_allowed>0x9000u?0x9000u:max_allowed);
 for(uint32_t i=0;i<DOS_MEM_SIZE;i++)mem[i]=0;
 if(dbx_guest_memory_init(&dosbox_guest_memory,mem,sizeof(mem))!=0)return 0;
 uint32_t load=phys(DOS_LOAD_SEG,0);
 init_psp(DOS_PSP_SEG,args);
 uint32_t image=image_size;if(load+image>DOS_MEM_SIZE)return 0;
 for(uint32_t i=0;i<image;i++)mem[load+i]=dos_file[header+i];
 for(uint32_t i=0;i<relocs;i++){uint32_t q=(uint32_t)reloff+i*4u;uint16_t off=mz16(dos_file+q),sg=mz16(dos_file+q+2);if((uint32_t)sg*16u+off+1u>=image)return 0;uint32_t a=phys(DOS_LOAD_SEG+sg,off);uint16_t v=(uint16_t)(mem[a]|((uint16_t)mem[phys(DOS_LOAD_SEG+sg,(uint16_t)(off+1))]<<8));v=(uint16_t)(v+DOS_LOAD_SEG);mem[a]=v&255;mem[phys(DOS_LOAD_SEG+sg,(uint16_t)(off+1))]=v>>8;}
 for(unsigned i=0;i<8;i++)r[i]=0;
 for(unsigned i=0;i<DOS_HANDLE_COUNT;i++){dos_handle_open[i]=0;dos_handle_size[i]=dos_handle_pos[i]=0;}
 dos_dta_seg=DOS_PSP_SEG;dos_dta_off=0x80;flags=2;dos_exit_code=0;dos_pending_key=-1;dos_current_drive=0;dos_mem_init((uint16_t)min_required,initial);
 for(unsigned i=0;i<4;i++)seg[i]=DOS_PSP_SEG;
 seg[1]=(uint16_t)(DOS_LOAD_SEG+cs);seg[2]=(uint16_t)(DOS_LOAD_SEG+ss);seg[3]=DOS_PSP_SEG;seg[0]=DOS_PSP_SEG;r[4]=sp;
 return run_loaded(ip0);
}

int dos_run_exe(const char *name){return dos_run_exe_args(name,"");}

int dos_run_file_args(const char *name,const char *args){
 if(!name||!*name)return 0;
 unsigned n=0,last=0;while(name[n]&&n<120){if(name[n]=='/'||name[n]=='\\')last=n+1;++n;}
 if(name[n])return 0;
 int has_ext=0;for(unsigned i=last;i<n;i++)if(name[i]=='.')has_ext=1;
 if(has_ext){
  if(n>=4&&name[n-4]=='.'&&(name[n-3]=='E'||name[n-3]=='e')&&(name[n-2]=='X'||name[n-2]=='x')&&(name[n-1]=='E'||name[n-1]=='e'))return dos_run_exe_args(name,args);
  if(n>=4&&name[n-4]=='.'&&(name[n-3]=='C'||name[n-3]=='c')&&(name[n-2]=='O'||name[n-2]=='o')&&(name[n-1]=='M'||name[n-1]=='m'))return dos_run_com_args(name,args);
  return 0;
 }
 char candidate[128];for(unsigned i=0;i<n;i++)candidate[i]=name[i];uint32_t file_size=0;
 candidate[n]='.';candidate[n+1]='C';candidate[n+2]='O';candidate[n+3]='M';candidate[n+4]=0;
 if(fat32_read_file(candidate,dos_file,sizeof(dos_file),&file_size))return dos_run_com_args(candidate,args);
 candidate[n+1]='E';candidate[n+2]='X';candidate[n+3]='E';
 if(fat32_read_file(candidate,dos_file,sizeof(dos_file),&file_size))return dos_run_exe_args(candidate,args);
 return 0;
}
int dos_run_file(const char *name){return dos_run_file_args(name,"");}
int dos_run_file_upstream_args(const char *name,const char *args){dos_use_upstream=1;int result=dos_run_file_args(name,args);dos_use_upstream=0;return result;}

void pc_speaker_beep(uint32_t hz,uint32_t ms){
 if(hz<20)hz=20;
 if(hz>20000)hz=20000;
 if(ms>2000)ms=2000;
 uint32_t divisor=1193182u/hz;
 uint8_t old=inb(0x61);
 outb(0x43,0xB6);outb(0x42,(uint8_t)divisor);outb(0x42,(uint8_t)(divisor>>8));
 outb(0x61,(uint8_t)(old|3u));
 /* Calibrated only approximately; a proper PIT clock is a future improvement. */
 volatile uint32_t loops=ms*12000u;
 while(loops--)__asm__ volatile("pause");
 outb(0x61,(uint8_t)(old&~3u));
}
