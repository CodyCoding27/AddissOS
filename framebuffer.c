#include <stdint.h>
#include "framebuffer.h"
#include "multiboot.h"
#include "paging.h"
#define FB_VIRTUAL 0xE0000000u
#define FONT_W 5
#define FONT_H 7
static uint32_t *pixels;
static uint32_t width,height,pitch;
static uint32_t console_x=8,console_y=8;
static const uint8_t font[43][7]={
{14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
{30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},
{7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
{17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},
{30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
{17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
{14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
{30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
{14,16,16,30,17,17,14},{31,1,2,4,8,8,8},
{14,17,17,14,17,17,14},{14,17,17,15,1,1,14},
{0,0,0,0,0,0,0},{0,4,4,31,4,4,0},
{0,4,4,0,4,4,0},{16,8,8,4,2,2,1},{16,8,4,8,16,0,0},
{1,2,2,4,8,8,16},{0,0,0,0,0,4,4}
};
static int glyph_index(char c){
 if(c>='a'&&c<='z')c-=32;
 if(c>='A'&&c<='Z')return c-'A';
 if(c>='0'&&c<='9')return 26+c-'0';
 if(c==' ')return 36;
 if(c=='-')return 37;
 if(c==':')return 38;
 if((uint8_t)c==92u)return 39;
 if(c=='>')return 40;
 if(c=='/')return 41;
 if(c=='.')return 42;
 return 36;
}
int framebuffer_init(const struct multiboot_info *m){
 if(!m||!(m->flags&MULTIBOOT_INFO_FRAMEBUFFER)||m->framebuffer_type!=1||m->framebuffer_bpp!=32)return 0;
 if(m->framebuffer_addr>0xFFFFFFFFu||m->framebuffer_width<800u||m->framebuffer_height<600u)return 0;
 width=m->framebuffer_width;height=m->framebuffer_height;pitch=m->framebuffer_pitch;
 if(pitch<width*4u||!pitch||height>0x400000u/pitch)return 0;
 uint32_t bytes=pitch*height,phys=(uint32_t)m->framebuffer_addr;
 if(!paging_map_framebuffer(phys,bytes))return 0;
 pixels=(uint32_t *)(FB_VIRTUAL+(phys&4095u));
 framebuffer_console_clear();
 return 1;
}
int framebuffer_available(void){return pixels!=0;}
void framebuffer_rect(uint32_t x,uint32_t y,uint32_t w,uint32_t h,uint32_t rgb){
 if(!pixels||x>=width||y>=height)return;
 if(w>width-x)w=width-x;
 if(h>height-y)h=height-y;
 uint32_t color=0xFF000000u|(rgb&0xFFFFFFu);
 for(uint32_t yy=0;yy<h;++yy){
  uint32_t *row=(uint32_t *)((uint8_t *)pixels+(y+yy)*pitch)+x;
  for(uint32_t xx=0;xx<w;++xx)row[xx]=color;
 }
}
void framebuffer_text(uint32_t x,uint32_t y,const char *s,uint32_t rgb){
 if(!pixels||!s)return;
 while(*s){
  char c=*s++;
  if(c=='\n'){y+=18;x=8;continue;}
  const uint8_t *g=font[glyph_index(c)];
  for(uint32_t ry=0;ry<FONT_H;++ry)
   for(uint32_t rx=0;rx<FONT_W;++rx)
    if(g[ry]&(1u<<(FONT_W-1-rx)))framebuffer_rect(x+rx*2,y+ry*2,2,2,rgb);
  x+=12;
  if(x+10>=width){x=8;y+=18;}
 }
}
void framebuffer_console_clear(void){
 if(!pixels)return;
 framebuffer_rect(0,0,width,height,0x000000);
 console_x=8;console_y=8;
}
void framebuffer_console_put(char c){
 if(!pixels)return;
 if(c=='\n'){console_x=8;console_y+=18;}
 else if(c=='\b'){
  if(console_x>=20)console_x-=12;
  framebuffer_rect(console_x,console_y,12,18,0x000000);
 }else{
  char s[2]={c,0};
  framebuffer_text(console_x,console_y,s,0xFFFFFF);
  console_x+=12;
  if(console_x+12>=width){console_x=8;console_y+=18;}
 }
 if(console_y+18>=height)framebuffer_console_clear();
}


/* Render the guest's CGA 320x200 2-bpp framebuffer into the Multiboot
 * framebuffer. The guest memory uses the real CGA odd/even scanline layout. */
void framebuffer_dos_cga(const uint8_t *memory,uint8_t palette,uint8_t mode){
 if(!pixels||!memory)return;
 uint32_t dw=width,dh=(width*200u)/320u;
 if(dh>height){dh=height;dw=(height*320u)/200u;}
 uint32_t ox=(width-dw)/2u,oy=(height-dh)/2u;
 uint32_t colors[4];
 if(mode==5u || (palette&0x10u)){
  colors[0]=0x000000u;colors[1]=0x55FFFFu;colors[2]=0xFF55FFu;colors[3]=0xFFFFFFu;
 }else{
  colors[0]=0x000000u;colors[1]=0x55FF55u;colors[2]=0xFF5555u;colors[3]=0xFFFF55u;
 }
 if(palette&0x20u){for(unsigned i=1;i<4;i++){uint32_t c=colors[i];colors[i]=(((c>>16)&255u)*3u/4u<<16)|(((c>>8)&255u)*3u/4u<<8)|((c&255u)*3u/4u);}}
 uint32_t black=0xFF000000u;
 for(uint32_t y=0;y<dh;y++){
  uint32_t sy=(y*200u)/dh;
  uint32_t bank=(sy&1u)?0x2000u:0u;
  uint32_t row=bank+(sy>>1)*80u;
  uint32_t *dst=(uint32_t *)((uint8_t *)pixels+(oy+y)*pitch)+ox;
  for(uint32_t x=0;x<dw;x++){
   uint32_t sx=(x*320u)/dw;
   uint8_t packed=memory[0xB8000u+row+(sx>>2)];
   uint8_t index=(uint8_t)((packed>>(6u-((sx&3u)*2u)))&3u);
   dst[x]=0xFF000000u|colors[index];
  }
 }
 /* Clear unused letterbox rows without disturbing the rendered area. */
 if(oy)framebuffer_rect(0,0,width,oy,0);
 if(oy+dh<height)framebuffer_rect(0,oy+dh,width,height-(oy+dh),0);
 (void)black;
}
