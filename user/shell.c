#include <stdint.h>
#define SYS_EXIT 0u
#define SYS_WRITE 1u
#define SYS_READCHAR 2u
#define SYS_CLEAR 3u
#define SYS_REBOOT 4u
#define SYS_LS 5u
#define SYS_CAT 6u
#define SYS_EXEC 7u
#define SYS_HALT 8u
#define SYS_BEEP 14u
#define SYS_DOS_RUN 13u
#define SYS_CHDIR 18u
#define SYS_GETCWD 19u
#define SYS_DOSBOX_RUN 20u

static int32_t syscall4(uint32_t n,uint32_t a,uint32_t b,uint32_t c) {
 int32_t r;__asm__ volatile("int $0x80":"=a"(r):"a"(n),"b"(a),"c"(b),"d"(c):"memory");return r;
}
static void print(const char *s){uint32_t n=0;while(s[n])++n;syscall4(SYS_WRITE,(uint32_t)s,n,0);}
static char getch(void){return (char)syscall4(SYS_READCHAR,0,0,0);}
static char lower(char c){return c>='A'&&c<='Z'?c+32:c;}
static int equal(const char*a,const char*b){while(*a&&*b&&lower(*a)==lower(*b)){++a;++b;}return !*a&&!*b;}
static int prefix(const char*s,const char*p){while(*p)if(lower(*s++)!=lower(*p++))return 0;return 1;}
static void prompt(void){char cwd[128];if(syscall4(SYS_GETCWD,(uint32_t)cwd,sizeof(cwd),0)==0){print("A:");print(cwd);print(">");}else print("A:\\>");}
static void execute(char *line){
 if(!*line)return;
 if(equal(line,"help")||equal(line,"/?")){
  print("Commands: HELP DIR CD [PATH] TYPE FILE CLS VER REBOOT EXIT BEEP DOS filename [ARGS] DOSBOX filename [ARGS] RUN file.ELF\n");
  print("DOS filename [ARGS] runs supported COM/MZ EXE programs. Example: DOS DEMO.COM hello\n");
  print("DOSBOX runs the upstream DOSBox-X 80186-class real-mode core with AddissOS DOS services.\n");
  print("Example: DOSBOX DEMO.COM hello\n");
  print("It is an early 80186-class real-mode port, not the complete DOSBox-X machine.\n");
  print("Directories support FAT32 8.3 names; filesystem is read-only.\n");
 }else if(equal(line,"ver"))print("AddissOS 0.9 [32-bit x86] FAT32 directories + DOS subset + ELF32\n");
 else if(equal(line,"dir")||equal(line,"ls"))syscall4(SYS_LS,0,0,0);
 else if(prefix(line,"type ")||prefix(line,"cat ")){char*n=line+(prefix(line,"type ")?5:4);if(syscall4(SYS_CAT,(uint32_t)n,0,0)!=0)print("Could not read file.\n");}
 else if(prefix(line,"cd ")){char*p=line+3;if(syscall4(SYS_CHDIR,(uint32_t)p,0,0)!=0)print("CD: directory not found or invalid path.\n");}
 else if(equal(line,"cd")){if(syscall4(SYS_CHDIR,(uint32_t)"\\",0,0)!=0)print("CD: unable to change to root.\n");}
 else if(prefix(line,"dos ")){char*n=line+4;while(*n==' ')++n;char*a=n;while(*a&&*a!=' ')++a;if(*a){*a++=0;while(*a==' ')++a;}else a=(char*)"";if(!syscall4(SYS_DOS_RUN,(uint32_t)n,(uint32_t)a,0))print("[DOS] Program could not run (unsupported instruction/API, invalid executable, or file not found).\n");}
 else if(prefix(line,"dosbox ")){char*n=line+7;while(*n==' ')++n;char*a=n;while(*a&&*a!=' ')++a;if(*a){*a++=0;while(*a==' ')++a;}else a=(char*)"";if(!syscall4(SYS_DOSBOX_RUN,(uint32_t)n,(uint32_t)a,0))print("[DOSBox-X 80186] Program could not run (unsupported instruction/API, invalid executable, or file not found).\n");}
 else if(equal(line,"beep")){syscall4(SYS_BEEP,880,150,0);print("[PC speaker] 880 Hz test tone.\n");}
 else if(prefix(line,"run ")){if(syscall4(SYS_EXEC,(uint32_t)(line+4),0,0)!=0)print("Could not execute ELF program.\n");}
 else if(equal(line,"cls")||equal(line,"clear"))syscall4(SYS_CLEAR,0,0,0);
 else if(equal(line,"reboot")){print("Restarting system...\n");syscall4(SYS_REBOOT,0,0,0);}
 else if(equal(line,"exit")){print("Halting system.\n");syscall4(SYS_HALT,0,0,0);}
 else if(prefix(line,"echo ")){print(line+5);print("\n");}
 else if(syscall4(SYS_EXEC,(uint32_t)line,0,0)!=0)print("Bad command or file name. Type HELP.\n");
}
void user_main(void){
 char line[128];print("AddissOS command interpreter [Version 0.9]\nFAT32 directory navigation enabled (8.3 names).\nType HELP for commands.\n\n");
 for(;;){uint32_t length=0;prompt();
  for(;;){char c=getch();if(c=='\n'){print("\n");line[length]=0;break;}if(c=='\b'){if(length){--length;print("\b");}continue;}if((unsigned char)c<32||length>=sizeof(line)-1)continue;line[length++]=c;syscall4(SYS_WRITE,(uint32_t)&line[length-1],1,0);}
  execute(line);
 }
}
