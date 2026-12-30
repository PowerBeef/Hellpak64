// SPDX-License-Identifier: GPL-2.0-or-later
/* Tiny headless Linux frontend for ParaLLEl-N64 (software RDP + LLE RSP).
   Inputs are scheduled in retro_run calls, usually at VI cadence. */
#include "libretro.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <zlib.h>
#define MAXPIX (2048u * 1536u)
#define GET(k,d) (getenv(k) ? getenv(k) : (d))
static unsigned frame,step,last,width,height,lastPicture;
static const char *prefix;
static unsigned char rgb[3*MAXPIX+1536],coded[4*MAXPIX];
static struct retro_core_option_v2_definition *defs;
static unsigned long long samples, active, refreshed;
static unsigned peak, nEvents;
static int pixels=0,quit=0;
static FILE *raw;
static char cwd[4096];
struct Event {int pad,start,end,mask,x,y;};
static struct Event events[512];
static void fatal(const char *s){fprintf(stderr,"error: %s\n",s);exit(2);}
static void logcore(enum retro_log_level l,const char *fmt,...){
 if(l<RETRO_LOG_WARN && !getenv("VERBOSE"))return;
 va_list ap;va_start(ap,fmt);vfprintf(stderr,fmt,ap);va_end(ap);
}
static const char *getvar(const char *key){
 if(!strncmp(key,"parallel-n64-",13)){
  const char *k=key+13;
  if(!strcmp(k,"gfxplugin"))return "angrylion";
  if(!strcmp(k,"OverrideSaveType") && getenv("FLASH"))return "FLASH_RAM";
  if(!strcmp(k,"rspplugin"))return GET("RSP","parallel");
  if(!strcmp(k,"cpucore"))return GET("CPU","dynamic_recompiler");
  if(!strcmp(k,"disable_expmem"))return getenv("NO_PAK")?"disabled":"enabled";
  if(!strcmp(k,"angrylion-multithread"))return GET("THREADS","off");
  if(!strcmp(k,"angrylion-vioverlay"))return GET("VI","Unfiltered");
  if(!strcmp(k,"alt-map"))return "enabled";
 }
 if(defs)for(struct retro_core_option_v2_definition *d=defs;d->key;d++)if(!strcmp(d->key,key))return d->default_value?d->default_value:d->values[0].value;
 return NULL;
}
static bool env(unsigned cmd, void *p){
 switch(cmd){
 case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback*)p)->log=logcore;return true;
 case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char**)p=cwd;return true;
 case RETRO_ENVIRONMENT_GET_CAN_DUPE: *(bool*)p=true;return true;
 case RETRO_ENVIRONMENT_GET_LANGUAGE: *(unsigned*)p=RETRO_LANGUAGE_ENGLISH;return true;
 case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: pixels=*(int*)p;return pixels==RETRO_PIXEL_FORMAT_XRGB8888;
 case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS: return true;
 case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: *(unsigned*)p=2;return true;
 case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:defs=((struct retro_core_options_v2*)p)->definitions;return true;
 case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL:defs=((struct retro_core_options_v2_intl*)p)->us->definitions;return true;
 case RETRO_ENVIRONMENT_GET_VARIABLE: {struct retro_variable *v=p;v->value=getvar(v->key);return v->value!=NULL;}
 case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:*(bool*)p=false;return true;
 case RETRO_ENVIRONMENT_SET_MESSAGE:fprintf(stderr,"OSD: %s\n",((struct retro_message*)p)->msg);return true;
 case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:case RETRO_ENVIRONMENT_SET_GEOMETRY:case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO: return true;
 case RETRO_ENVIRONMENT_SHUTDOWN:quit=1;return true;
 default:return false;
 }
}
static void emit32(FILE *fp, uint32_t x){uint32_t y=__builtin_bswap32(x);if(fwrite(&y,4,1,fp)!=1)fatal("write");}
static void chunk(FILE *fp,const char *kind,const void *buf,int n){
 emit32(fp,n);fwrite(kind,1,4,fp);uLong crc=crc32(0,(const Bytef*)kind,4);
 if(n>0){fwrite(buf,1,n,fp);crc=crc32(crc,buf,n);}
 emit32(fp,crc);
}
static void save_png(const char *path,int announce){
 FILE *fp=fopen(path,"wb");if(!fp)fatal(path);
 fwrite("\211PNG\r\n\032\n",1,8,fp);
 uint8_t hdr[13]={0,0,width>>8,width,0,0,height>>8,height,8,2,0,0,0};
 chunk(fp,"IHDR",hdr,13);
 uLongf z=sizeof coded,n=(3*width+1)*height;
 if(compress2(coded,&z,rgb,n,3)!=Z_OK)fatal("compress");
 chunk(fp,"IDAT",coded,z);chunk(fp,"IEND",NULL,0);fclose(fp);
 if(!announce)return;
 printf("%s %ux%u source=%u rgb_crc=%08lx\n",path,width,height,lastPicture,crc32(0,rgb,n));fflush(stdout);
}
static void snap(void){
 char path[4096];snprintf(path,sizeof path,"%s-%05u.png",prefix,frame);
 save_png(path,1);
}
static void video(const void *data,unsigned w,unsigned h,size_t pitch){
 if(!data)return;
 if(data==RETRO_HW_FRAME_BUFFER_VALID || w>2048||h>1536||pixels!=RETRO_PIXEL_FORMAT_XRGB8888)fatal("expected software XRGB8888");
 if(w==0||h==0)return;
 width=w;height=h;lastPicture=frame;refreshed++;
 for(unsigned y=0;y<h;y++){
  const uint8_t *src=(const uint8_t*)data+y*pitch;
  uint8_t *dst=rgb+y*(3*w+1);*dst++=0;
  for(unsigned x=0;x<w;x++,src+=4){*dst++=src[2];*dst++=src[1];*dst++=src[0];}
 }
}
static size_t batch(const int16_t *p,size_t n){
 if(p){if(raw)fwrite(p,4,n,raw);for(size_t i=0;i<n*2;i++){unsigned x=abs((int)p[i]);if(x>peak)peak=x;active+=!!x;}}
 samples+=n;return n;
}
static void sample(int16_t l,int16_t r){int16_t b[]={l,r};batch(b,1);}
static void poll(void){}
static int16_t input(unsigned pad,unsigned device,unsigned index,unsigned id){
 int x=0,y=0,b=0;
 for(unsigned i=0;i<nEvents;i++){
  struct Event e=events[i];
  if(pad+1!=(unsigned)e.pad || frame<(unsigned)e.start||frame>(unsigned)e.end)continue;
  b|=e.mask;x+=e.x;y+=e.y;
 }
 if(device==RETRO_DEVICE_JOYPAD)return id==RETRO_DEVICE_ID_JOYPAD_MASK?b:id<16?((b>>id)&1):0;
 if(device==RETRO_DEVICE_ANALOG && index==RETRO_DEVICE_INDEX_ANALOG_LEFT){int v=id==RETRO_DEVICE_ID_ANALOG_X?x:y;return v>32767?32767:v< -32767?-32767:v;}
 return 0;
}
static void parse(const char *s){
 if(nEvents>=512)fatal("too many events");
 struct Event *e=&events[nEvents++];char cmd[256]={0};
 if(sscanf(s,"%d:%d-%d:%255s",&e->pad,&e->start,&e->end,cmd)!=4||e->pad<1||e->pad>4||e->start<0||e->end<e->start)fatal("input must be PAD:FROM-TO:A+B");
 const char *btn[]={"A","B","L","START","UP","DOWN","LEFT","RIGHT","CD","CU","CL","CR","Z","R"};
 for(char *j=strtok(cmd,"+");j;j=strtok(NULL,"+")){
  int n=0;while(n<14&&strcmp(j,btn[n]))n++;
  if(n<14)e->mask|=1<<n;
  else if(!strcmp(j,"FWD"))e->y=-32767;
  else if(!strcmp(j,"BACK"))e->y=32767;
  else if(!strcmp(j,"SL"))e->x=-32767;
  else if(!strcmp(j,"SR"))e->x=32767;
  else if(j[0]=='X')e->x=atoi(j+1);
  else if(j[0]=='Y')e->y=atoi(j+1);
  else fatal(j);
 }
}
static void memfile(unsigned area,const char *p,int readin){
 void *m=retro_get_memory_data(area);size_t n=retro_get_memory_size(area);if(!m||!n)return;
 FILE *f=fopen(p,readin?"rb":"wb");if(!f){if(readin)return;fatal(p);}
 if((readin?fread(m,1,n,f):fwrite(m,1,n,f))!=n)fatal("memory file size");
 fclose(f);
}
int main(int count,char **args){
 if(count<5)fatal("run ROM PREFIX LAST STEP [1:30-45:A+FWD ...]");
 prefix=args[2];last=atoi(args[3]);step=atoi(args[4]);
 for(int i=5;i<count;i++)parse(args[i]);
 if(!getcwd(cwd,sizeof cwd))fatal("cwd");
 FILE *f=fopen(args[1],"rb");if(!f)fatal(args[1]);fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);
 void *mem=malloc(n);if(!mem||fread(mem,1,n,f)!=(size_t)n)fatal("read ROM");fclose(f);
 if(getenv("PCM")){raw=fopen(getenv("PCM"),"wb");if(!raw)fatal("raw audio");}
 retro_set_environment(env);retro_set_video_refresh(video);retro_set_input_poll(poll);retro_set_input_state(input);
 retro_set_audio_sample(sample);retro_set_audio_sample_batch(batch);retro_init();
 struct retro_system_info si;retro_get_system_info(&si);fprintf(stderr,"%s %s\n",si.library_name,si.library_version);
 struct retro_game_info g={args[1],mem,n,NULL};
 if(!retro_load_game(&g))fatal("load_game");
 if(getenv("SAVE"))memfile(RETRO_MEMORY_SAVE_RAM,getenv("SAVE"),1);
 for(int i=0;i<4;i++)retro_set_controller_port_device(i,i<atoi(GET("PADS","4"))?RETRO_DEVICE_JOYPAD:RETRO_DEVICE_NONE);
 struct retro_system_av_info av;retro_get_system_av_info(&av);fprintf(stderr,"rate %.2f Hz, audio %.2f Hz, system RAM %zu\n",av.timing.fps,av.timing.sample_rate,retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM));
 unsigned probe=(unsigned)strtoul(GET("F64PROBE","0"),NULL,16)&0x7fffff;
 uint32_t observed=~0u; unsigned start=0;
 for(frame=1;frame<=last&&!quit;frame++){
  retro_run();
  if(width&&(frame==last||(step&&frame%step==0)))snap();
  if(probe) {
   if(probe+256>retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM))fatal("probe outside RAM");
   const uint32_t *p=(uint32_t *)((char*)retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM)+probe);
   if(p[0]==0xf64012a5 && p[1]*256+p[2]!=observed) {
    observed=p[1]*256+p[2]; start=frame;
    if(p[2]==100){fprintf(stderr,"done,%u\n",p[1]);break;}
   }
   // One full VI after the DP fence so the queued image reached display.
   if(p[0]==0xf64012a5 && p[2]>=10 && p[2]<=13 && frame==start+1){
        const uint8_t *m=retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        uint32_t addr=p[12]&0x7fffff;
        if(addr+64000>retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM))fatal("view outside RAM");
        uint8_t logical[64000];
        for(unsigned j=0;j<sizeof logical;j++)logical[j]=m[(addr+j)^3];
        if(width!=320 || height!=240)fatal("unexpected video dimensions");
        if(getenv("F64MAPSHOTS") && p[1]<100 && p[2]==10){
            const char *dir=getenv("F64MAPSHOTS");
            char path[4096];
            if(!p[3])snprintf(path,sizeof path,"%s/P1-E%uM%u.png",dir,p[4],p[5]);
            else snprintf(path,sizeof path,"%s/%s-MAP%02u.png",dir,p[3]==1?"P2":"DM",p[5]);
            save_png(path,0);
        }
        fprintf(stderr,"view");
        for(unsigned i=1;i<=27;i++)if(i!=12)fprintf(stderr,",%u",p[i]);
        fprintf(stderr,",%08lx,%08lx\n",(unsigned long)crc32(0,logical,sizeof logical),
               (unsigned long)crc32(0,rgb,height*(3*width+1)));
   }
   if(p[0]==0xf64012a5 && ((p[2]>=20 && p[2]<=29)||(p[2]>=40 && p[2]<=61)) && frame==start+1){
        const uint8_t *m=retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        uint32_t post=p[12]&0x7fffff,pre=p[28]&0x7fffff;
        if(post+64000>retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM) ||
           pre+64000>retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM))fatal("layer outside RAM");
        uint8_t canvas[64000],base[64000],delta[64000];
        unsigned changed=0;
        for(unsigned j=0;j<sizeof canvas;j++){
            canvas[j]=m[(post+j)^3];base[j]=m[(pre+j)^3];
            delta[j]=base[j]^canvas[j];changed+=delta[j]!=0;
        }
        if(width!=320||height!=240)fatal("unexpected video dimensions");
        fprintf(stderr,"%s",p[2]>=40?"route":"scene");
        for(unsigned i=1;i<=31;i++)if(i!=12 && i!=28)fprintf(stderr,",%u",p[i]);
        if(p[2]>=40)for(unsigned i=32;i<52;i++)fprintf(stderr,",%u",p[i]);
        fprintf(stderr,",%u,%08lx,%08lx,%08lx,%08lx\n",changed,
               (unsigned long)crc32(0,base,sizeof base),(unsigned long)crc32(0,delta,sizeof delta),
               (unsigned long)crc32(0,canvas,sizeof canvas),(unsigned long)crc32(0,rgb,height*(3*width+1)));
   }
   if (getenv("F64PROBE_DETAIL") && p[0]==0xf64012a5 && frame==start+1 &&
       ((p[2]>=10 && p[2]<=13) || (p[2]>=20 && p[2]<=29) || (p[2]>=40 && p[2]<=61))) {
       fprintf(stderr,"audit,%u,%u",p[1],p[2]);
       for(unsigned i=52;i<62;i++)fprintf(stderr,",%u",p[i]);
       fputc('\n',stderr);
   }
   if(frame-start>2600){if(width)snap();fprintf(stderr,"probe stalled at %u\n",frame);break;}
  }
 }
 if(getenv("DUMP"))memfile(RETRO_MEMORY_SYSTEM_RAM,getenv("DUMP"),0);
 if(getenv("SAVE"))memfile(RETRO_MEMORY_SAVE_RAM,getenv("SAVE"),0);
 if(raw)fclose(raw);
 fprintf(stderr,"frames=%u, refreshed=%llu, samples=%llu, active=%llu, peak=%u\n",frame-1,refreshed,samples,active,peak);
 retro_unload_game();retro_deinit();free(mem);return (!width||quit)?1:0;
}
