#include "fat32.h"
#include "ata.h"
#include "vga.h"
#include "memory.h"

#define SECTOR_SIZE 512u
#define FAT32_EOC 0x0FFFFFF8u
#define FAT32_BAD 0x0FFFFFF7u
#define FAT32_MASK 0x0FFFFFFFu
#define ATTR_DIRECTORY 0x10u
#define ATTR_VOLUME_ID 0x08u
#define ATTR_LONG_NAME 0x0Fu

struct fat_dir_entry {
    char name[8], extension[3];
    uint8_t attributes, reserved, creation_time_tenths;
    uint16_t creation_time, creation_date, access_date, cluster_high;
    uint16_t write_time, write_date, cluster_low;
    uint32_t file_size;
} __attribute__((packed));

static uint32_t fat_start, data_start, cluster_count, root_cluster, cwd_cluster;
static uint8_t sectors_per_cluster;
static int mounted;
static char cwd_path[128] = "\\";

static uint16_t le16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int power_of_two(uint32_t v) { return v && !(v & (v - 1u)); }

static int parse_bpb(uint32_t start, const uint8_t *b) {
    if (b[510] != 0x55 || b[511] != 0xAA) return 0;
    uint16_t bytes=le16(b+11), reserved=le16(b+14);
    uint8_t spc=b[13], fats=b[16];
    uint32_t total=le16(b+19); if(!total) total=le32(b+32);
    uint32_t fatsz=le16(b+22); if(!fatsz) fatsz=le32(b+36);
    uint32_t root=le32(b+44)&FAT32_MASK;
    if(bytes!=512 || !power_of_two(spc) || spc>128 || !reserved ||
       !fats || fats>2 || !fatsz || !total || root<2) return 0;
    uint32_t overhead=(uint32_t)reserved+(uint32_t)fats*fatsz;
    if(overhead>=total) return 0;
    uint32_t clusters=(total-overhead)/spc;
    if(clusters<65525u || clusters>0x0FFFFFF5u ||
       fatsz*128u<clusters+2u || root>=clusters+2u) return 0;
    fat_start=start+reserved; data_start=start+overhead;
    sectors_per_cluster=spc; cluster_count=clusters; root_cluster=root;
    return 1;
}

int fat32_init(void) {
    uint8_t sec[512]; mounted=0;
    if(!ata_init() || !ata_read_sector(0,sec)) return 0;
    if(parse_bpb(0,sec)) { mounted=1; cwd_cluster=root_cluster; cwd_path[0]='\\';cwd_path[1]=0;return 1; }
    if(sec[510]!=0x55 || sec[511]!=0xAA) return 0;
    for(uint32_t i=0;i<4;++i) {
        const uint8_t *e=sec+446+i*16; uint8_t type=e[4]; uint32_t start=le32(e+8);
        if((type==0x0B || type==0x0C) && start && ata_read_sector(start,sec) && parse_bpb(start,sec)) {
            mounted=1; cwd_cluster=root_cluster;cwd_path[0]='\\';cwd_path[1]=0;return 1;
        }
    }
    return 0;
}
int fat32_is_mounted(void) { return mounted; }
static uint32_t cluster_lba(uint32_t c) {
    if(c<2 || c>=cluster_count+2u) return 0;
    return data_start+(c-2u)*sectors_per_cluster;
}
static int next_cluster(uint32_t c,uint32_t *n) {
    uint8_t sec[512]; uint32_t off=c*4u;
    if(!ata_read_sector(fat_start+off/512u,sec)) return 0;
    *n=le32(sec+off%512u)&FAT32_MASK; return 1;
}
static int valid_next(uint32_t n) {
    return n>=2 && n<cluster_count+2u && n<FAT32_EOC;
}
static int name_matches(const struct fat_dir_entry *e,const char *name) {
    if(name[0]=='.' && name[1]==0) return e->name[0]=='.' && e->name[1]==' ';
    if(name[0]=='.' && name[1]=='.' && name[2]==0) return e->name[0]=='.' && e->name[1]=='.';
    char w[11]; for(uint32_t i=0;i<11;++i) w[i]=' ';
    uint32_t n=0,p=0;
    while(name[n] && name[n]!='.' && p<8) { char c=name[n++]; if(c>='a'&&c<='z')c-=32; w[p++]=c; }
    if(name[n]=='.') { ++n;p=8;while(name[n]&&p<11){char c=name[n++];if(c>='a'&&c<='z')c-=32;w[p++]=c;} }
    if(name[n]) return 0;
    return memcmp(e->name,w,8)==0 && memcmp(e->extension,w+8,3)==0;
}
static uint32_t entry_cluster(const struct fat_dir_entry *e) {
    return (((uint32_t)e->cluster_high<<16)|e->cluster_low)&FAT32_MASK;
}
static int find_in_dir(uint32_t dir,const char *name,struct fat_dir_entry *out) {
    uint8_t sec[512]; uint32_t visited=0;
    while(valid_next(dir) && visited++<cluster_count) {
        uint32_t base=cluster_lba(dir); if(!base)return 0;
        for(uint32_t s=0;s<sectors_per_cluster;++s) {
            if(!ata_read_sector(base+s,sec))return 0;
            const struct fat_dir_entry *es=(const struct fat_dir_entry *)sec;
            for(uint32_t i=0;i<16;++i) {
                const struct fat_dir_entry *e=&es[i];
                if(e->name[0]==0x00)return 0;
                if((uint8_t)e->name[0]==0xE5 || e->attributes==ATTR_LONG_NAME ||
                   (e->attributes&ATTR_VOLUME_ID))continue;
                if(name_matches(e,name)){memcpy(out,e,sizeof(*out));return 1;}
            }
        }
        uint32_t n;if(!next_cluster(dir,&n)||n==FAT32_BAD||!valid_next(n))return 0;dir=n;
    }
    return 0;
}

/* Resolve an 8.3 path from the current directory. Both slash styles work. */
static int resolve(const char *path,uint32_t *parent,struct fat_dir_entry *result) {
    if(!mounted || !path || !*path)return 0;
    char work[256];uint32_t len=0;
    while(path[len] && len<sizeof(work)-1){work[len]=path[len];++len;}
    if(path[len])return 0;work[len]=0;
    uint32_t dir=cwd_cluster;
    if(work[0]=='/' || work[0]=='\\')dir=root_cluster;
    if(((work[0]>='A'&&work[0]<='Z')||(work[0]>='a'&&work[0]<='z'))&&work[1]==':') {
        dir=root_cluster;
        for(uint32_t i=0;i+1<len;++i)work[i]=work[i+2];
        len-=2;work[len]=0;
    }
    uint32_t i=0;
    while(work[i]=='/'||work[i]=='\\')++i;
    if(!work[i]) { if(parent)*parent=dir; if(result)memset(result,0,sizeof(*result));return 2; }
    while(i<len) {
        char part[13];uint32_t n=0;
        while(work[i] && work[i]!='/' && work[i]!='\\') {
            if(n>=12)return 0;part[n++]=work[i++];
        }
        part[n]=0;while(work[i]=='/'||work[i]=='\\')++i;
        if(!n || (n==1&&part[0]=='.'))continue;
        struct fat_dir_entry e;
        if(!find_in_dir(dir,part,&e))return 0;
        if(work[i]) {
            if(!(e.attributes&ATTR_DIRECTORY))return 0;
            dir=entry_cluster(&e);if(!valid_next(dir))return 0;
        } else {
            if(parent)*parent=dir;if(result)memcpy(result,&e,sizeof(e));return 1;
        }
    }
    if(parent)*parent=dir;if(result)memset(result,0,sizeof(*result));return 2;
}

int fat32_change_dir(const char *path) {
    if(!mounted||!path)return 0;
    if(!*path)return 1;
    char work[256];uint32_t len=0;
    while(path[len]&&len<255){work[len]=path[len];++len;}if(path[len])return 0;work[len]=0;
    uint32_t dir=cwd_cluster; char newpath[128]; uint32_t used=0;
    if(work[0]=='/'||work[0]=='\\'||(work[1]==':')){dir=root_cluster;newpath[used++]='\\';}
    else {for(uint32_t j=0;cwd_path[j]&&used<127;++j)newpath[used++]=cwd_path[j];}
    uint32_t i=0;if(work[1]==':')i=2;while(work[i]=='/'||work[i]=='\\')++i;
    if(!work[i] && (work[0]=='/'||work[0]=='\\'||work[1]==':')){cwd_cluster=root_cluster;cwd_path[0]='\\';cwd_path[1]=0;return 1;}
    while(i<len) {
        char part[13];uint32_t n=0;
        while(work[i]&&work[i]!='/'&&work[i]!='\\'){if(n>=12)return 0;part[n++]=work[i++];}
        part[n]=0;while(work[i]=='/'||work[i]=='\\')++i;
        if(!n||(n==1&&part[0]=='.'))continue;
        if(n==2&&part[0]=='.'&&part[1]=='.') {
            if(dir!=root_cluster){
                struct fat_dir_entry up;
                if(find_in_dir(dir,"..",&up)){
                    uint32_t parent=entry_cluster(&up);
                    /* FAT32 commonly stores the root's parent cluster as 0. */
                    if(parent<2u || parent>=cluster_count+2u)parent=root_cluster;
                    dir=parent;
                }else{
                    /* A missing/corrupt '..' entry must not strand navigation. */
                    dir=root_cluster;
                }
                if(used>1){if(newpath[used-1]=='\\')--used;while(used>1&&newpath[used-1]!='\\')--used;}
            }
            continue;
        }
        struct fat_dir_entry e;if(!find_in_dir(dir,part,&e)||!(e.attributes&ATTR_DIRECTORY))return 0;
        dir=entry_cluster(&e);if(!valid_next(dir))return 0;
        if(used>1&&newpath[used-1]!='\\')newpath[used++]='\\';
        for(uint32_t j=0;j<n&&used<126;++j)newpath[used++]=part[j];
    }
    newpath[used]=0;cwd_cluster=dir;memcpy(cwd_path,newpath,used+1);return 1;
}
int fat32_get_cwd(char *out,uint32_t cap) {
    if(!out||!cap)return 0;uint32_t n=0;while(cwd_path[n]&&n+1<cap){out[n]=cwd_path[n];++n;}
    if(cwd_path[n])return 0;out[n]=0;return 1;
}

static void copy_entry_name(char *out,const struct fat_dir_entry *e) {
    uint32_t n=0;for(uint32_t j=0;j<8&&e->name[j]!=' ';++j)out[n++]=e->name[j];
    uint32_t ext=0;while(ext<3&&e->extension[ext]!=' ')++ext;
    if(ext){out[n++]='.';for(uint32_t j=0;j<ext;++j)out[n++]=e->extension[j];}out[n]=0;
}
uint32_t fat32_list_entries(struct fat32_user_entry *out,uint32_t cap) {
    if(!mounted||!out||!cap)return 0;uint32_t count=0,dir=cwd_cluster,visited=0;uint8_t sec[512];
    while(valid_next(dir)&&visited++<cluster_count&&count<cap){
        uint32_t base=cluster_lba(dir);if(!base)break;
        for(uint32_t s=0;s<sectors_per_cluster&&count<cap;++s){
            if(!ata_read_sector(base+s,sec))return count;
            const struct fat_dir_entry *es=(const struct fat_dir_entry *)sec;
            for(uint32_t i=0;i<16&&count<cap;++i){const struct fat_dir_entry *e=&es[i];
                if(e->name[0]==0)return count;
                if((uint8_t)e->name[0]==0xE5||e->attributes==ATTR_LONG_NAME||(e->attributes&ATTR_VOLUME_ID))continue;
                if(e->name[0]=='.' && (e->name[1]==' ' || e->name[1]=='.'))continue;
                copy_entry_name(out[count].name,e);out[count].size=e->file_size;out[count].attributes=e->attributes;++count;
            }
        }
        uint32_t next;if(!next_cluster(dir,&next)||!valid_next(next)||next==FAT32_BAD)break;dir=next;
    }return count;
}
static char find_pattern[13];
static uint32_t find_cluster,find_visited;
static uint8_t find_sector,find_entry;
static int find_active;

static int wildcard_match_ci(const char *p,const char *s){
 if(*p=='*'){
  while(*p=='*')++p;
  if(!*p)return 1;
  do{if(wildcard_match_ci(p,s))return 1;}while(*s++);
  return 0;
 }
 if(!*p||!*s)return !*p&&!*s;
 if(*p!='?'&&*p!=*s){
  char a=*p,b=*s;
  if(a>='a'&&a<='z')a-=32;
  if(b>='a'&&b<='z')b-=32;
  if(a!=b)return 0;
 }
 return wildcard_match_ci(p+1,s+1);
}
int fat32_find_first(const char *pattern,struct fat32_user_entry *out){
 if(!mounted||!pattern||!out)return 0;
 uint32_t n=0;while(pattern[n]&&n<12){find_pattern[n]=pattern[n];++n;}
 if(pattern[n])return 0;
 find_pattern[n]=0;
 if(!n||(n==3&&find_pattern[0]=='*'&&find_pattern[1]=='.'&&find_pattern[2]=='*')){find_pattern[0]='*';find_pattern[1]=0;}
 find_cluster=cwd_cluster;find_visited=0;find_sector=0;find_entry=0;find_active=1;
 return fat32_find_next(out);
}
int fat32_find_next(struct fat32_user_entry *out){
 if(!find_active||!out)return 0;
 uint8_t sec[512];
 while(valid_next(find_cluster)&&find_visited<cluster_count){
  uint32_t base=cluster_lba(find_cluster);if(!base){find_active=0;return 0;}
  if(find_sector>=sectors_per_cluster){
   uint32_t next;if(!next_cluster(find_cluster,&next)||!valid_next(next)||next==FAT32_BAD){find_active=0;return 0;}
   find_cluster=next;++find_visited;find_sector=0;find_entry=0;continue;
  }
  if(!ata_read_sector(base+find_sector,sec)){find_active=0;return 0;}
  const struct fat_dir_entry *es=(const struct fat_dir_entry *)sec;
  while(find_entry<16){
   const struct fat_dir_entry *e=&es[find_entry++];
   if(e->name[0]==0){find_active=0;return 0;}
   if((uint8_t)e->name[0]==0xE5||e->attributes==ATTR_LONG_NAME||(e->attributes&ATTR_VOLUME_ID))continue;
   if(e->name[0]=='.'&&(e->name[1]==' '||e->name[1]=='.'))continue;
   struct fat32_user_entry candidate;
   copy_entry_name(candidate.name,e);candidate.size=e->file_size;candidate.attributes=e->attributes;
   if(wildcard_match_ci(find_pattern,candidate.name)){*out=candidate;return 1;}
  }
  ++find_sector;find_entry=0;
 }
 find_active=0;return 0;
}
uint32_t fat32_list_root_entries(struct fat32_user_entry *out,uint32_t cap) {
    uint32_t save=cwd_cluster;cwd_cluster=root_cluster;uint32_t n=fat32_list_entries(out,cap);cwd_cluster=save;return n;
}
void fat32_list_root(void) {
    struct fat32_user_entry entries[64];uint32_t n=fat32_list_entries(entries,64);
    if(!mounted){vga_print("FAT32: no volume mounted\n");return;}
    for(uint32_t i=0;i<n;++i){vga_print(entries[i].name);if(entries[i].attributes&ATTR_DIRECTORY)vga_put('/');vga_put('\n');}
    if(n==64)vga_print("[listing capped at 64 entries]\n");
}

int fat32_read_file(const char *name,void *buffer,uint32_t cap,uint32_t *size_out) {
    if(!mounted||!buffer)return 0;struct fat_dir_entry e;
    if(resolve(name,0,&e)!=1||(e.attributes&ATTR_DIRECTORY)||e.file_size>cap)return 0;
    uint32_t remaining=e.file_size,copied=0,cluster=entry_cluster(&e),visited=0;uint8_t sec[512];
    while(remaining&&valid_next(cluster)&&visited++<cluster_count){
        uint32_t base=cluster_lba(cluster);if(!base)return 0;
        for(uint32_t s=0;s<sectors_per_cluster&&remaining;++s){
            if(!ata_read_sector(base+s,sec))return 0;uint32_t amount=remaining<512?remaining:512;
            memcpy((uint8_t*)buffer+copied,sec,amount);copied+=amount;remaining-=amount;
        }
        if(!remaining)break;uint32_t next;if(!next_cluster(cluster,&next)||next==FAT32_BAD||!valid_next(next))return 0;cluster=next;
    }
    if(remaining)return 0;if(size_out)*size_out=copied;return 1;
}
int fat32_cat(const char *name) {
    uint8_t sec[512];struct fat_dir_entry e;
    if(!mounted){vga_print("TYPE: FAT32 volume not mounted\n");return 0;}
    if(resolve(name,0,&e)!=1||(e.attributes&ATTR_DIRECTORY)){vga_print("TYPE: file not found\n");return 0;}
    uint32_t remaining=e.file_size,cluster=entry_cluster(&e),visited=0;
    while(remaining&&valid_next(cluster)&&visited++<cluster_count){
        uint32_t base=cluster_lba(cluster);if(!base)return 0;
        for(uint32_t s=0;s<sectors_per_cluster&&remaining;++s){
            if(!ata_read_sector(base+s,sec)){vga_print("\nTYPE: disk read error\n");return 0;}
            uint32_t amount=remaining<512?remaining:512;for(uint32_t i=0;i<amount;++i)vga_put((char)sec[i]);remaining-=amount;
        }
        if(!remaining)break;uint32_t next;if(!next_cluster(cluster,&next)||next==FAT32_BAD||!valid_next(next))return 0;cluster=next;
    }
    if(remaining){vga_print("\nTYPE: corrupt cluster chain\n");return 0;}if(e.file_size)vga_put('\n');return 1;
}
