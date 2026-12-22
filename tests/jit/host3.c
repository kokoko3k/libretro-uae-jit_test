/* minimal libretro frontend (Linux/Windows): host3 core opts content frames outdir
   env FIRE=<seconds> FIRESTART=<frame>: press fire (joypad B, ports 0 and 1) for 6 frames every FIRE seconds (50 fps)
   env KEY=<seconds> KEYSTART=<frame> KEYHOLD=<frames> KEYCODE=<retro key, default 32 = space>: same with a keyboard key */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include "libretro.h"
static char keys[256][128], vals[256][256]; static int nk, frame, fmt, firing;
static const char *outdir; static const void *last; static unsigned W,H; static size_t P;
static void logcb(enum retro_log_level l, const char *f, ...){va_list a;va_start(a,f);if(getenv("HLOG"))vfprintf(stderr,f,a);va_end(a);}
static retro_keyboard_event_t keycb;
static double now(void);
#ifdef _WIN32
static double cpu_now(void){FILETIME c,e,k,u;GetProcessTimes(GetCurrentProcess(),&c,&e,&k,&u);return (((unsigned long long)k.dwHighDateTime<<32|k.dwLowDateTime)+((unsigned long long)u.dwHighDateTime<<32|u.dwLowDateTime))*1e-7;}
static void sleep_s(double d){Sleep((DWORD)(d*1000));}
#else
static double cpu_now(void){struct timespec c;clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&c);return c.tv_sec+c.tv_nsec*1e-9;}
static void sleep_s(double d){struct timespec ts={(time_t)d,(long)((d-(time_t)d)*1e9)};nanosleep(&ts,0);}
#endif
static retro_time_t perf_usec(void){return (retro_time_t)(now()*1e6);}
static bool env(unsigned cmd, void *d){
 switch(cmd){
 case RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK: keycb=((struct retro_keyboard_callback*)d)->callback; return true;
 case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: case RETRO_ENVIRONMENT_GET_CONTENT_DIRECTORY:
   *(const char**)d=outdir; return true;
 case RETRO_ENVIRONMENT_GET_VARIABLE:{struct retro_variable*v=d;int i;for(i=0;i<nk;i++)if(!strcmp(keys[i],v->key)){v->value=vals[i];return true;}v->value=NULL;return false;}
 case RETRO_ENVIRONMENT_GET_PERF_INTERFACE: ((struct retro_perf_callback*)d)->get_time_usec=perf_usec; return true;
 case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: fmt=*(int*)d; return true;
 case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback*)d)->log=logcb; return true;
 case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool*)d=false; return true;
 default: return false; }
}
static void video(const void *d,unsigned w,unsigned h,size_t p){if(d){last=d;W=w;H=h;P=p;}}
static void aud(int16_t l,int16_t r){} static size_t audb(const int16_t*d,size_t n){return n;}
static void poll(void){}
static int16_t state(unsigned port,unsigned dev,unsigned idx,unsigned id){
 if(firing && dev==RETRO_DEVICE_JOYPAD && id==RETRO_DEVICE_ID_JOYPAD_B) return 1; return 0; }
static void shot(void){
 char n[512]; unsigned x,y; FILE*f; if(!last)return; snprintf(n,sizeof n,"%s/f%05d.ppm",outdir,frame);
 f=fopen(n,"wb"); if(!f)return; fprintf(f,"P6\n%u %u\n255\n",W,H);
 for(y=0;y<H;y++)for(x=0;x<W;x++){unsigned char c[3];
  if(fmt==RETRO_PIXEL_FORMAT_XRGB8888){uint32_t v=((const uint32_t*)((const char*)last+y*P))[x];c[0]=v>>16;c[1]=v>>8;c[2]=v;}
  else{uint16_t v=((const uint16_t*)((const char*)last+y*P))[x];c[0]=(v>>11)<<3;c[1]=((v>>5)&63)<<2;c[2]=(v&31)<<3;}
  fwrite(c,1,3,f);}
 fclose(f);
}
static double now(void){
#ifdef _WIN32
 LARGE_INTEGER f,c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart/f.QuadPart;
#else
 struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec/1e9;
#endif
}
#ifdef _WIN32
#define SYM(h,n) GetProcAddress((HMODULE)(h),n)
#define CLOSELIB(h) FreeLibrary((HMODULE)(h))
#else
#define SYM(h,n) dlsym(h,n)
#define CLOSELIB(h) dlclose(h)
#endif
int main(int argc,char**argv){
 void*h; FILE*f; char line[512]; int n; int hold=6, every=1000, fire=0, firestart=99999999; double t0,t1; int key=0, keystart=99999999, keyhold=10, keycode=32, keyon=0;
 if(argc<6){fprintf(stderr,"usage: core opts content frames outdir\n");return 1;}
 outdir=argv[5]; n=atoi(argv[4]);
 if(getenv("SHOTEVERY"))every=atoi(getenv("SHOTEVERY")); if(getenv("FIREHOLD"))hold=atoi(getenv("FIREHOLD")); if(getenv("FIRE"))fire=atoi(getenv("FIRE"))*50; if(getenv("FIRESTART"))firestart=atoi(getenv("FIRESTART"));
 if(getenv("KEY"))key=atoi(getenv("KEY"))*50; if(getenv("KEYSTART"))keystart=atoi(getenv("KEYSTART")); if(getenv("KEYHOLD"))keyhold=atoi(getenv("KEYHOLD")); if(getenv("KEYCODE"))keycode=atoi(getenv("KEYCODE"));
 f=fopen(argv[2],"r"); while(f&&fgets(line,sizeof line,f)){if(sscanf(line,"%127s = \"%255[^\"]\"",keys[nk],vals[nk])==2)nk++;} if(f)fclose(f);
again:
#ifdef _WIN32
 h=LoadLibraryA(argv[1]); if(!h){fprintf(stderr,"LoadLibrary failed %lu\n",GetLastError());return 1;}
#else
 h=dlopen(argv[1],RTLD_NOW); if(!h){fprintf(stderr,"%s\n",dlerror());return 1;}
#endif
#define S(r,name,args) r (*name) args = (r (*) args)SYM(h,#name)
 S(void,retro_set_environment,(retro_environment_t)); S(void,retro_set_video_refresh,(retro_video_refresh_t));
 S(void,retro_set_audio_sample,(retro_audio_sample_t)); S(void,retro_set_audio_sample_batch,(retro_audio_sample_batch_t));
 S(void,retro_set_input_poll,(retro_input_poll_t)); S(void,retro_set_input_state,(retro_input_state_t));
 S(void,retro_init,(void)); S(bool,retro_load_game,(const struct retro_game_info*)); S(void,retro_run,(void)); S(void,retro_set_controller_port_device,(unsigned,unsigned));
 retro_set_environment(env); retro_set_video_refresh(video); retro_set_audio_sample(aud); retro_set_audio_sample_batch(audb);
 retro_set_input_poll(poll); retro_set_input_state(state); retro_init();
 t0=now(); double cpu0=0;
 {struct retro_game_info g={0}; g.path=argv[3]; if(!retro_load_game(&g)){fprintf(stderr,"load failed\n");return 1;}}
 retro_set_controller_port_device(0,1); retro_set_controller_port_device(1,1);
 cpu0=cpu_now();
 double tp=now(); int pace=getenv("PACE")?atoi(getenv("PACE")):0;
 for(frame=1;frame<=n;frame++){
  firing = fire && frame>=firestart && ((frame-firestart)%fire)<hold;
  if(key && keycb){int on=frame>=keystart && ((frame-keystart)%key)<keyhold; if(on!=keyon){keyon=on; keycb(on,keycode,keycode,0);}}
  retro_run(); if(frame%every==0)shot();
  if(pace){double due=tp+frame*0.02; double d=due-now(); if(d>0)sleep_s(d);}}
 t1=now();
 {double cpu1=cpu_now(); printf("OK %d frames in %.2f s = %.1f fps cpu %.2f s (%.0f%% of one core)\n",n,t1-t0,n/(t1-t0),cpu1-cpu0,100*(cpu1-cpu0)/(t1-tp));} fflush(stdout);
/* env RELOAD=1 (keep the library) or 2 (dlclose + dlopen again), RELOAD_GAME=<path>: what RetroArch does when a second game is loaded */
 if(getenv("RELOAD") && getenv("RELOAD_GAME") && argv[3]!=getenv("RELOAD_GAME")){
  S(void,retro_unload_game,(void)); S(void,retro_deinit,(void));
  retro_unload_game(); retro_deinit();
  if(atoi(getenv("RELOAD"))==2) CLOSELIB(h);
  argv[3]=getenv("RELOAD_GAME"); goto again;
 }
 _Exit(0);
}
