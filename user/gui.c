#include <stdint.h>
#define SYS_READCHAR 2u
#define SYS_FB_AVAILABLE 9u
#define SYS_FB_RECT 10u
#define SYS_FB_TEXT 11u
#define SYS_FS_LIST 12u
#define SYS_MOUSE_STATE 15u
#define SYS_WAIT_EVENT 16u
#define SYS_TRY_READCHAR 17u
#define SYS_CHDIR 18u
#define SYS_GETCWD 19u

#define C_BG       0x321D3Bu
#define C_PANEL    0x21142Au
#define C_PINK     0xF18BCBu
#define C_HOTPINK  0xD94B9Bu
#define C_GOLD     0xE8BD62u
#define C_CREAM    0xFFF1D0u
#define C_INK      0x49304Fu
#define C_MUTED    0x8C718Du
#define C_GREEN    0x547C68u
#define C_SELECT  0xF5D2E5u

struct rect {uint32_t x,y,w,h,color;};
struct text {uint32_t x,y,color;const char *s;};
struct file_entry {char name[13];uint32_t size;uint32_t attributes;};
struct mouse_state {int32_t x,y;uint32_t buttons;};

static int32_t call(uint32_t n,uint32_t a,uint32_t b,uint32_t c){
 int32_t r;__asm__ volatile("int $0x80":"=a"(r):"a"(n),"b"(a),"c"(b),"d"(c):"memory");return r;
}
static void fill(uint32_t x,uint32_t y,uint32_t w,uint32_t h,uint32_t c){
 struct rect r={x,y,w,h,c};call(SYS_FB_RECT,(uint32_t)&r,0,0);
}
static void label(uint32_t x,uint32_t y,const char *s,uint32_t c){
 struct text t={x,y,c,s};call(SYS_FB_TEXT,(uint32_t)&t,0,0);
}
static uint32_t slen(const char *s){uint32_t n=0;while(s[n])++n;return n;}
static void frame(uint32_t x,uint32_t y,uint32_t w,uint32_t h,const char *title){
 fill(x,y,w,h,C_CREAM);fill(x,y,w,30,C_PANEL);fill(x+2,y+2,w-4,26,C_PINK);
 label(x+12,y+9,title,C_PANEL);fill(x+w-25,y+7,14,14,C_GOLD);
 fill(x+2,y+32,w-4,h-34,0xFFF9EA);
}
static void taskbar(const char *status){
 fill(0,566,800,34,C_PANEL);fill(10,572,112,22,C_HOTPINK);
 label(25,578,"[KROMER] MENU",C_CREAM);label(590,578,status,C_GOLD);
}
static void desktop(void){
 fill(0,0,800,600,C_BG);fill(0,0,800,5,C_GOLD);fill(0,5,800,31,C_PANEL);
 label(16,14,"ADDISSOS  //  THE DEAL DESKTOP",C_PINK);label(650,14,"V 0 9",C_GOLD);
 fill(26,68,70,70,C_HOTPINK);fill(34,76,54,54,C_GOLD);label(28,148,"DISK FILES",C_CREAM);
 fill(26,198,70,70,C_GOLD);fill(34,206,54,54,C_PINK);label(28,278,"SYSTEM",C_CREAM);
 fill(26,328,70,70,C_PANEL);fill(34,336,54,54,C_HOTPINK);label(28,408,"ABOUT",C_CREAM);
 frame(150,82,530,408,"WELCOME, VALUED CUSTOMER!");
 label(180,142,"A SMALL, ACTUAL DESKTOP. NO SUBSCRIPTION.",C_INK);
 fill(180,170,466,2,C_GOLD);label(180,198,"OPEN A TOOL:",C_HOTPINK);
 fill(180,228,218,78,0xFBE0EF);fill(180,228,5,78,C_HOTPINK);
 label(198,248,"1  FILE MANAGER",C_INK);label(198,276,"BROWSE FAT32 FOLDERS",C_MUTED);
 fill(418,228,228,78,0xF8E9BD);fill(418,228,5,78,C_GOLD);
 label(436,248,"2  SYSTEM INFO",C_INK);label(436,276,"HARDWARE AND STATUS",C_MUTED);
 label(180,344,"Q  -  EXIT TO COMMAND PROMPT",C_INK);
 label(180,382,"TIP: CLICK AN ICON OR PRESS 1 / 2.",C_HOTPINK);
 taskbar("DESKTOP READY");
}
static uint32_t get_cwd(char *out,uint32_t cap){
 if(call(SYS_GETCWD,(uint32_t)out,cap,0)!=0){out[0]='\\';out[1]=0;return 0;}
 return slen(out);
}
static void files_window(int selected){
 struct file_entry entries[32];char cwd[128];
 uint32_t count=(uint32_t)call(SYS_FS_LIST,(uint32_t)entries,32,0);
 uint32_t pathlen=get_cwd(cwd,sizeof(cwd));
 fill(0,0,800,566,C_BG);frame(74,42,652,500,"FILE EXPLORER  //  VOLUME A:");
 label(102,88,"PATH:",C_HOTPINK);label(154,88,cwd,C_INK);
 fill(102,112,596,2,C_GOLD);label(110,130,"NAME",C_INK);
 label(510,130,"TYPE",C_INK);label(610,130,"SIZE",C_INK);
 uint32_t shown=count<16?count:16;
 for(uint32_t i=0;i<shown;++i){
  uint32_t y=158+i*21;
  if((int)i==selected)fill(102,y-3,596,20,C_SELECT);
  else if(i&1)fill(102,y-3,596,20,0xF7EBD8);
  label(116,y,entries[i].name,(int)i==selected?C_HOTPINK:C_INK);
  if(entries[i].attributes&0x10u)label(510,y,"FOLDER",C_HOTPINK);
  else label(510,y,"FILE",C_GREEN);
  if(!(entries[i].attributes&0x10u)){
   /* Size is displayed in decimal without requiring a formatting library. */
   char digits[11];uint32_t n=entries[i].size,k=0;
   if(!n)digits[k++]='0';else{char rev[10];uint32_t q=0;while(n&&q<10){rev[q++]=(char)('0'+n%10);n/=10;}while(q)digits[k++]=rev[--q];}
   digits[k]=0;label(610,y,digits,C_INK);
  }else label(610,y,"--",C_MUTED);
 }
 if(!count)label(116,166,"THIS DIRECTORY IS EMPTY.",C_MUTED);
 if(count>shown)label(116,502,"LIST LIMITED TO 16 ITEMS; USE THE SHELL FOR LARGE FOLDERS.",C_MUTED);
 else if(count&&selected>=0&&(uint32_t)selected<count)label(116,502,"ENTER: OPEN FOLDER     UP/DOWN: SELECT",C_MUTED);
 else label(116,502,"BACKSPACE: PARENT FOLDER     HOME: ROOT",C_MUTED);
 label(116,520,"Q: DESKTOP     CLICK A ROW, THEN PRESS ENTER",C_MUTED);
 (void)pathlen;taskbar("FAT32 BROWSER");
}
static void system_window(void){
 fill(0,0,800,566,C_BG);frame(104,62,592,470,"SYSTEM STATUS  //  CONTROL PANEL");
 label(136,132,"ADDISSOS VERSION 0.9",C_HOTPINK);
 label(136,170,"CPU MODE  INTEL 80386 PROTECTED MODE",C_INK);
 label(136,204,"NATIVE APPS  ELF32 / I386",C_INK);
 label(136,238,"FILESYSTEM  READ-ONLY FAT32, NESTED DIRECTORIES",C_INK);
 label(136,272,"DISPLAY  VBE LINEAR FRAMEBUFFER",C_INK);
 label(136,306,"INPUT  PS/2 KEYBOARD + AUXILIARY MOUSE",C_INK);
 label(136,340,"DOS  REAL-MODE INTERPRETER, LIMITED API/OPCODES",C_MUTED);
 label(136,374,"WINDOWS / LINUX  NOT IMPLEMENTED",C_MUTED);
 label(136,440,"Q - BACK TO DESKTOP",C_MUTED);taskbar("SYSTEM INFO");
}
static void draw_pointer(int x,int y){
 for(int i=0;i<11;i++){int w=i<6?1+(i/2):4-(i-6)/2;
  fill((uint32_t)x,(uint32_t)(y+i),(uint32_t)w,1,0x21142A);
  if(w>2)fill((uint32_t)(x+1),(uint32_t)(y+i+1),(uint32_t)(w-2),1,C_CREAM);
 }
}
static void render_view(int view,int selected,int x,int y){
 if(view==1)files_window(selected);else if(view==2)system_window();else desktop();
 draw_pointer(x,y);
}
static int list_count(void){
 struct file_entry e[32];int n=call(SYS_FS_LIST,(uint32_t)e,32,0);
 return n<0?0:n>32?32:n;
}
static void enter_selected(int selected){
 if(selected<0)return;
 struct file_entry e[32];int n=call(SYS_FS_LIST,(uint32_t)e,32,0);
 if(n<0||selected>=n||!(e[selected].attributes&0x10u))return;
 call(SYS_CHDIR,(uint32_t)e[selected].name,0,0);
}
void user_main(void){
 if(!call(SYS_FB_AVAILABLE,0,0,0)){
  for(;;){char c=(char)call(SYS_READCHAR,0,0,0);if(c=='q'||c=='Q')return;}
 }
 int view=0,selected=0,oldview=-1,oldsel=-1,oldx=-1,oldy=-1,oldbuttons=0;
 struct mouse_state m={400,300,0};render_view(view,selected,m.x,m.y);
 for(;;){
  char key=0;call(SYS_WAIT_EVENT,0,0,0);
  call(SYS_TRY_READCHAR,(uint32_t)&key,0,0);call(SYS_MOUSE_STATE,(uint32_t)&m,0,0);
  int changed=0;
  if(key=='q'||key=='Q'){if(view==0)return;view=0;changed=1;}
  else if(view==0&&(key=='1'||key=='2')){view=key=='1'?1:2;selected=0;changed=1;}
  else if(view==0&&key=='\n'){view=1;selected=0;changed=1;}
  else if(view==1){
   int count=list_count();
   if(key=='j'||key=='J'||key=='s'||key=='S'){if(selected<count-1)selected++;changed=1;}
   else if(key=='k'||key=='K'||key=='w'||key=='W'){if(selected>0)selected--;changed=1;}
   else if(key=='\n'){enter_selected(selected);selected=0;changed=1;}
   else if(key==8||key==127){call(SYS_CHDIR,(uint32_t)"..",0,0);selected=0;changed=1;}
   else if(key=='h'||key=='H'){call(SYS_CHDIR,(uint32_t)"\\",0,0);selected=0;changed=1;}
   else if(key=='g'||key=='G'){selected=0;changed=1;}
  }
  int pressed=(m.buttons&1u)&&!(oldbuttons&1);
  if(pressed){
   if(view==0&&m.y>=228&&m.y<=306){
    if(m.x>=180&&m.x<=398){view=1;selected=0;changed=1;}
    else if(m.x>=418&&m.x<=646){view=2;changed=1;}
   }else if(view==0&&m.x>=26&&m.x<=96&&m.y>=68&&m.y<=138){view=1;selected=0;changed=1;}
   else if(view==0&&m.x>=26&&m.x<=96&&m.y>=198&&m.y<=268){view=2;changed=1;}
   else if(view==1&&m.y>=155&&m.y<491){
    int row=(m.y-155)/21;if(row<list_count()){selected=row;changed=1;}
   }
  }
  if(view!=oldview||selected!=oldsel||m.x!=oldx||m.y!=oldy||changed){
   render_view(view,selected,m.x,m.y);oldview=view;oldsel=selected;oldx=m.x;oldy=m.y;
  }
  oldbuttons=(int)m.buttons;
 }
}
