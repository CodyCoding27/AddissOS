#include <stdint.h>
#include "syscall.h"
#include "vga.h"
#include "keyboard.h"
#include "ports.h"
#include "fat32.h"
#include "initrd.h"
#include "elf.h"
#include "paging.h"
#include "memory.h"
#include "framebuffer.h"
#include "dos.h"
#include "mouse.h"
#define SYS_EXIT 0u
#define SYS_WRITE 1u
#define SYS_READCHAR 2u
#define SYS_CLEAR 3u
#define SYS_REBOOT 4u
#define SYS_LS 5u
#define SYS_CAT 6u
#define SYS_EXEC 7u
#define SYS_HALT 8u
#define SYS_FB_AVAILABLE 9u
#define SYS_FB_RECT 10u
#define SYS_FB_TEXT 11u
#define SYS_FS_LIST 12u
#define SYS_DOS_RUN 13u
#define SYS_BEEP 14u
#define SYS_MOUSE_STATE 15u
#define SYS_WAIT_EVENT 16u
#define SYS_TRY_READCHAR 17u
#define SYS_CHDIR 18u
#define SYS_GETCWD 19u
#define SYS_DOSBOX_RUN 20u
#define USER_BASE 0x00400000u
#define USER_LIMIT 0x00800000u
#define USER_STACK_BASE 0x00800000u
#define USER_STACK_LIMIT 0x00810000u
#define EXEC_BUFFER_SIZE (1024u*1024u)
static uint8_t exec_buffer[EXEC_BUFFER_SIZE];
uint32_t syscall_new_eip;
struct fb_rect_request {uint32_t x,y,w,h,color;};
struct fb_text_request {uint32_t x,y,color;const char *text;};
static int range_in_region(uint32_t a,uint32_t n,uint32_t lo,uint32_t hi){return a>=lo&&a<hi&&n<=hi-a;}
static int user_range(uint32_t a,uint32_t n){return range_in_region(a,n,USER_BASE,USER_LIMIT)||range_in_region(a,n,USER_STACK_BASE,USER_STACK_LIMIT);}
static int copy_user_string(char *d,uint32_t s,uint32_t cap){for(uint32_t i=0;i<cap;++i){if(s>0xFFFFFFFFu-i||!user_range(s+i,1))return 0;d[i]=((const char *)s)[i];if(!d[i])return 1;}return 0;}
static void reset_user_stack(void){for(uint32_t p=USER_STACK_BASE;p<USER_STACK_LIMIT;p+=4096u)memset((void *)p,0,4096u);}
static int load_elf_image(const void *image,uint32_t size){
 struct elf_info info;
 if(elf_inspect(image,size,&info)||info.elf_class!=1u||info.data_encoding!=1u||info.kind!=ELF_KIND_EXECUTABLE||info.machine!=3u)return 0;
 uint32_t entry=0;if(elf_load(image,size,&entry))return 0;
 reset_user_stack();syscall_new_eip=entry;return 1;
}
static int execute_fat_file(const char *name){uint32_t size=0;if(!fat32_read_file(name,exec_buffer,sizeof(exec_buffer),&size))return 0;return load_elf_image(exec_buffer,size);}
static int reload_shell(void){uint32_t size=0;const void *p=initrd_find("bin/shell.elf",&size);return p&&load_elf_image(p,size);}
uint32_t syscall_handler(uint32_t number,uint32_t arg1,uint32_t arg2,uint32_t arg3){
 (void)arg3;
 switch(number){
 case SYS_EXIT:
  vga_clear();
  if(!reload_shell()){vga_print("\n[AddissOS] Could not reload command interpreter.\n");for(;;)__asm__ volatile("cli; hlt");}
  return 0;
 case SYS_WRITE:
  if(arg2>4096u||!user_range(arg1,arg2))return (uint32_t)-1;
  for(uint32_t i=0;i<arg2;++i)vga_put(((const char *)arg1)[i]);
  return arg2;
 case SYS_READCHAR:return (uint32_t)(unsigned char)keyboard_getchar();
 case SYS_CLEAR:vga_clear();return 0;
 case SYS_REBOOT:while(inb(0x64)&0x02){}outb(0x64,0xFE);for(;;)__asm__ volatile("cli; hlt");
 case SYS_LS:fat32_list_root();return 0;
 case SYS_CAT:{char p[64];if(!copy_user_string(p,arg1,sizeof(p)))return (uint32_t)-1;return (uint32_t)!fat32_cat(p);}
 case SYS_EXEC:{char p[64];if(!copy_user_string(p,arg1,sizeof(p)))return (uint32_t)-1;return execute_fat_file(p)?0:(uint32_t)-1;}
 case SYS_HALT:for(;;)__asm__ volatile("cli; hlt");
 case SYS_DOS_RUN:{char p[128],a[128];if(!copy_user_string(p,arg1,sizeof(p)))return 0;if(arg2&&!copy_user_string(a,arg2,sizeof(a)))return 0;if(!arg2)a[0]=0;return dos_run_file_args(p,a)?1u:0u;}
 case SYS_DOSBOX_RUN:{char p[128],a[128];if(!copy_user_string(p,arg1,sizeof(p)))return 0;if(arg2&&!copy_user_string(a,arg2,sizeof(a)))return 0;if(!arg2)a[0]=0;return dos_run_file_upstream_args(p,a)?1u:0u;}
 case SYS_BEEP:pc_speaker_beep(arg1,arg2);return 0;
 case SYS_MOUSE_STATE:{struct mouse_state s;if(!user_range(arg1,sizeof(s)))return (uint32_t)-1;mouse_get_state(&s);memcpy((void *)arg1,&s,sizeof(s));return 0;}
 case SYS_WAIT_EVENT:__asm__ volatile("sti; hlt");return 0;
 case SYS_TRY_READCHAR:{char c;if(!user_range(arg1,1))return (uint32_t)-1;if(!keyboard_try_getchar(&c))return 0;*(char *)arg1=c;return 1;}
 case SYS_CHDIR:{char p[128];if(!copy_user_string(p,arg1,sizeof(p)))return (uint32_t)-1;return fat32_change_dir(p)?0u:(uint32_t)-1;}
 case SYS_GETCWD:if(arg2>128u||!user_range(arg1,arg2))return (uint32_t)-1;return fat32_get_cwd((char *)arg1,arg2)?0u:(uint32_t)-1;
 case SYS_FB_AVAILABLE:return framebuffer_available()?1u:0u;
 case SYS_FS_LIST:{
  uint32_t cap=arg2; if(cap>32u)cap=32u;
  uint32_t bytes=cap*(uint32_t)sizeof(struct fat32_user_entry);
  if(!user_range(arg1,bytes))return (uint32_t)-1;
  return fat32_list_entries((struct fat32_user_entry *)arg1,cap);
 }
 case SYS_FB_RECT:{
  struct fb_rect_request r;
  if(!user_range(arg1,sizeof(r)))return (uint32_t)-1;
  memcpy(&r,(const void *)arg1,sizeof(r));
  if(r.w>800u||r.h>600u)return (uint32_t)-1;
  framebuffer_rect(r.x,r.y,r.w,r.h,r.color);return 0;
 }
 case SYS_FB_TEXT:{
  struct fb_text_request r;char text[128];
  if(!user_range(arg1,sizeof(r)))return (uint32_t)-1;
  memcpy(&r,(const void *)arg1,sizeof(r));
  if(!copy_user_string(text,(uint32_t)r.text,sizeof(text)))return (uint32_t)-1;
  framebuffer_text(r.x,r.y,text,r.color);return 0;
 }
 default:return (uint32_t)-1;
 }
}
