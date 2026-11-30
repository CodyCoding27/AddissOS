#include <stdint.h>
#include "vga.h"
#include "ports.h"
#include "framebuffer.h"
#define VGA_WIDTH 80
#define VGA_HEIGHT 25
static uint16_t *vga=(uint16_t *)0xB8000;
static int cursor_x=0,cursor_y=0;
static uint8_t color=0x0F;
static int dos_graphics_active;
static void update_cursor(void){
 uint16_t pos=cursor_y*VGA_WIDTH+cursor_x;
 outb(0x3D4,0x0F);outb(0x3D5,(uint8_t)pos);
 outb(0x3D4,0x0E);outb(0x3D5,(uint8_t)(pos>>8));
}
static void scroll(void){
 for(int i=0;i<VGA_WIDTH*(VGA_HEIGHT-1);++i)vga[i]=vga[i+VGA_WIDTH];
 for(int i=VGA_WIDTH*(VGA_HEIGHT-1);i<VGA_WIDTH*VGA_HEIGHT;++i)vga[i]=(color<<8)|' ';
 cursor_y=VGA_HEIGHT-1;
}
void vga_clear(void){
 cursor_x=cursor_y=0;
 if(framebuffer_available()){framebuffer_console_clear();return;}
 for(int i=0;i<VGA_WIDTH*VGA_HEIGHT;++i)vga[i]=(color<<8)|' ';
 update_cursor();
}
void vga_put(char c){
 if(dos_graphics_active)return;
 if(framebuffer_available()){framebuffer_console_put(c);return;}
 if(c=='\n'){cursor_x=0;cursor_y++;}
 else if(c=='\b'){
  if(cursor_x>0)cursor_x--;
  else if(cursor_y>0){cursor_y--;cursor_x=VGA_WIDTH-1;}
  vga[cursor_y*VGA_WIDTH+cursor_x]=(color<<8)|' ';
 }else{
  vga[cursor_y*VGA_WIDTH+cursor_x]=(color<<8)|(uint8_t)c;
  cursor_x++;
  if(cursor_x>=VGA_WIDTH){cursor_x=0;cursor_y++;}
 }
 if(cursor_y>=VGA_HEIGHT)scroll();
 update_cursor();
}
void vga_print(const char *s){while(*s)vga_put(*s++);}
void vga_setcolor(uint8_t c){color=c;}
void vga_get_cursor(uint8_t *row,uint8_t *column){
 if(row)*row=(uint8_t)cursor_y;
 if(column)*column=(uint8_t)cursor_x;
}
void vga_set_cursor(uint8_t row,uint8_t column){
 if(row>=VGA_HEIGHT)row=VGA_HEIGHT-1;
 if(column>=VGA_WIDTH)column=VGA_WIDTH-1;
 cursor_y=row;cursor_x=column;
 if(!framebuffer_available())update_cursor();
}
void vga_scroll_region(uint8_t top,uint8_t left,uint8_t bottom,uint8_t right,uint8_t lines,uint8_t fill){
 if(framebuffer_available()||top>=VGA_HEIGHT||left>=VGA_WIDTH||bottom>=VGA_HEIGHT||right>=VGA_WIDTH||top>bottom||left>right)return;
 uint8_t height=(uint8_t)(bottom-top+1);
 if(!lines||lines>height)lines=height;
 for(uint8_t y=top;y<=bottom;++y)for(uint8_t x=left;x<=right;++x){
  uint16_t value=(y+lines<=bottom)?vga[(y+lines)*VGA_WIDTH+x]:(uint16_t)((fill<<8)|' ');
  vga[y*VGA_WIDTH+x]=value;
 }
 update_cursor();
}


void vga_dos_graphics_begin(uint8_t mode,uint8_t palette){
 dos_graphics_active=1;
 if(!framebuffer_available()){
  /* CGA-compatible 320x200 colour graphics on a VGA adapter. */
  outb(0x3D8,mode==6u?0x1Eu:0x1Au);
  outb(0x3D9,palette);
 }else framebuffer_rect(0,0,0xFFFFFFFFu,0xFFFFFFFFu,0);
}
void vga_dos_graphics_render(const uint8_t *memory,uint8_t mode,uint8_t palette){
 if(!dos_graphics_active||!memory)return;
 if(framebuffer_available())framebuffer_dos_cga(memory,palette,mode);
 else{
  volatile uint8_t *vram=(volatile uint8_t *)0xB8000u;
  const uint8_t *src=memory+0xB8000u;
  for(uint32_t i=0;i<0x4000u;i++)vram[i]=src[i];
  outb(0x3D9,palette);
 }
}
void vga_dos_text_mode(void){
 if(!dos_graphics_active)return;
 dos_graphics_active=0;
 if(!framebuffer_available())outb(0x3D8,0x29u);
 vga_clear();
}
