#include "paging.h"
#define PAGE_SIZE 4096u
#define PAGE_PRESENT 0x001u
#define PAGE_WRITE 0x002u
#define PAGE_USER 0x004u
#define PAGE_WRITE_THROUGH 0x008u
#define PAGE_CACHE_DISABLE 0x010u
#define USER_BASE 0x00400000u
#define USER_LIMIT 0x00800000u
#define STACK_BASE 0x00800000u
#define STACK_LIMIT 0x00810000u
#define FB_VIRTUAL 0xE0000000u
static uint32_t page_directory[1024] __attribute__((aligned(PAGE_SIZE)));
static uint32_t page_tables[4][1024] __attribute__((aligned(PAGE_SIZE)));
static uint32_t framebuffer_table[1024] __attribute__((aligned(PAGE_SIZE)));
void paging_init(void)
{
    for(uint32_t i=0;i<1024;++i) page_directory[i]=0;
    for(uint32_t t=0;t<4;++t){
        for(uint32_t p=0;p<1024;++p){
            uint32_t a=(t*1024u+p)*PAGE_SIZE;
            page_tables[t][p]=a|PAGE_PRESENT|PAGE_WRITE;
        }
        page_directory[t]=(uint32_t)page_tables[t]|PAGE_PRESENT|PAGE_WRITE|PAGE_USER;
    }
    for(uint32_t i=0;i<1024;++i) framebuffer_table[i]=0;
}
int paging_map_user_page(uint32_t address,int writable)
{
    if(address&(PAGE_SIZE-1u)) return 0;
    if(!((address>=USER_BASE&&address<USER_LIMIT)||(address>=STACK_BASE&&address<STACK_LIMIT))) return 0;
    uint32_t di=address>>22,ti=(address>>12)&0x3FFu;
    if(di>=4) return 0;
    uint32_t flags=PAGE_PRESENT|PAGE_USER|(writable?PAGE_WRITE:0);
    page_tables[di][ti]=address|flags;
    return 1;
}
int paging_map_framebuffer(uint32_t physical,uint32_t size)
{
    if(!physical||!size||size>0x400000u) return 0;
    uint32_t base=physical&~(PAGE_SIZE-1u);
    uint32_t offset=physical-base;
    uint32_t span=(size+offset+PAGE_SIZE-1u)&~(PAGE_SIZE-1u);
    if(span>0x400000u) return 0;
    for(uint32_t i=0;i<span/PAGE_SIZE;++i)
        framebuffer_table[i]=(base+i*PAGE_SIZE)|PAGE_PRESENT|PAGE_WRITE|PAGE_WRITE_THROUGH|PAGE_CACHE_DISABLE;
    page_directory[FB_VIRTUAL>>22]=(uint32_t)framebuffer_table|PAGE_PRESENT|PAGE_WRITE;
    return 1;
}
void paging_enable(void)
{
    uint32_t cr3=(uint32_t)page_directory,cr0;
    __asm__ volatile("mov %0,%%cr3"::"r"(cr3):"memory");
    __asm__ volatile("mov %%cr0,%0":"=r"(cr0));
    cr0|=0x80010000u;
    __asm__ volatile("mov %0,%%cr0"::"r"(cr0):"memory");
}
uint32_t paging_user_stack_top(void){return STACK_LIMIT-16u;}
