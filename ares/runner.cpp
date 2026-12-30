// Minimal scripted frontend for the v148 N64 core. No changes to game RAM.
// SPDX-License-Identifier: ISC
#include <n64/n64.hpp>
#include <sstream>
#include <fstream>
#include <map>
#include <filesystem>
#include <cstdio>
#include <chrono>
#include <mutex>
#include <cmath>
#include <zlib.h>
namespace N=ares::Nintendo64;
namespace fs=std::filesystem;
namespace media {
auto operator+=(string& l,const string& r) -> string& {l.append(r);return l;}
struct Medium { static string name(string s){return s;} };
struct Nintendo64 {
  string location="F64 Nightshift",sha256;
#include "detect.inc"
}

const char *env(const char*k,const char*def=""){auto p=getenv(k);return p?p:def;}
int opt(const char*k,int d=0){return getenv(k)?atoi(getenv(k)):d;}
std::vector<u8> bytes(const std::string& path){
  std::ifstream f(path,std::ios::binary);
  if(!f)throw std::runtime_error("Cannot read "+path);
  return std::vector<u8>(std::istreambuf_iterator<char>(f),{});
}
struct Event {int p,lo,hi; std::string button;int value;};
struct Front:ares::Platform {
  ares::VFS::Pak sys=std::make_shared<vfs::directory>(),game=std::make_shared<vfs::directory>();
  std::vector<Event> events;
  std::string dir;
  int field=0,step=0,lastw=0,lasth=0,pads=4;std::atomic<int> videos{0};
  uint32_t crc=0;
  FILE* raw=nullptr,*pcm=nullptr,*csv=nullptr;
  int64_t samples=0,nonzero=0;
  int peak=0;
  std::mutex lock;
  std::vector<unsigned> watch;
  std::map<ares::Node::Object,int> indices;
  std::vector<uint32_t> scaled=std::vector<uint32_t>(640*480);
  void parse(std::string s){
    int p,lo,hi,pos=-1;
    if(sscanf(s.c_str(),"%d:%d-%d:%n",&p,&lo,&hi,&pos)!=3||pos<0||p<1||p>4||hi<lo)throw std::runtime_error("Use 1:40-56:START");
    std::istringstream line(s.substr(pos));std::string key;
    const std::map<std::string,std::string> alias={{"A","A"},{"B","B"},{"L","L"},{"R","R"},{"Z","Z"},{"START","Start"},{"DOWN","Down"},{"UP","Up"},{"LEFT","Left"},{"RIGHT","Right"},{"CU","C-Up"},{"CD","C-Down"},{"CL","C-Left"},{"CR","C-Right"}};
    while(std::getline(line,key,'+')){
      Event e{p,lo,hi,"",1};
      if(alias.count(key))e.button=alias.at(key);
      else if(key=="FWD"||key=="BACK"){e.button="Y-Axis";e.value=key=="FWD"?-32767:32767;}
      else if(key=="SL"||key=="SR"){e.button="X-Axis";e.value=key=="SL"?-32767:32767;}
      else if(key.size()>1&&(key[0]=='X'||key[0]=='Y')){e.button=key.substr(0,1)+"-Axis";e.value=std::stoi(key.substr(1));}
      else throw std::runtime_error("Bad button "+key);
      events.push_back(e);
    }
  }
  auto pak(ares::Node::Object o)->ares::VFS::Pak override {
    return o->name()=="Nintendo 64 Cartridge"?game:sys;
  }
  // SERIAL=1 copies the cartridge's debug text to the run log.
  auto log(ares::Node::Debugger::Tracer::Tracer,nall::string_view text)->void override {if(getenv("SERIAL"))fwrite(text.data(),1,text.size(),stderr);}
  auto status(nall::string_view msg)->void override {print("[ares] ",msg,"\n");}
  auto input(ares::Node::Input::Input node)->void override {
    auto p=indices.find(node->parent().lock());
    if(p==indices.end())return;
    int v=0;
    for(auto& e:events)if(p->second==e.p&&field>=e.lo&&field<=e.hi&&node->name()==e.button.c_str())v+=e.value;
    if(auto b=node->cast<ares::Node::Input::Button>())b->setValue(v!=0);
    if(auto a=node->cast<ares::Node::Input::Axis>())a->setValue(std::clamp(v,-32767,32767));
  }
  auto audio(ares::Node::Audio::Stream stream)->void override {
    double s[8]={};
    while(stream->pending()){
      auto ch=stream->read(s);
      if(!videos)continue;
      int16_t z[2];
      for(int c=0;c<2;c++){z[c]=(int16_t)lrint(std::clamp(s[ch>1?c:0],-1.,1.)*32767.);peak=std::max(peak,abs(z[c]));nonzero+=z[c]!=0;}
      samples++;if(pcm)fwrite(z,4,1,pcm);
    }
  }
  auto video(ares::Node::Video::Screen,const u32* data,u32 pitch,u32 w,u32 h)->void override {
    std::lock_guard guard(lock);
    if(w<10||h<10)return;
    if(w!=lastw||h!=lasth){fprintf(stderr,"Output %ux%u at frame %d\n",w,h,videos+1);lastw=w;lasth=h;}
    ++videos;
    for(unsigned y=0;y<480;y++){
      auto src=(const uint32_t*)((const char*)data+(y*h/480)*pitch);
      auto dst=scaled.data()+y*640;
      if(w==640)memcpy(dst,src,640*4);else for(unsigned x=0;x<640;x++)dst[x]=src[x*w/640];
    }
    crc=crc32(0,(const Bytef*)scaled.data(),scaled.size()*4);
    if(raw)fwrite(scaled.data(),4,scaled.size(),raw);
    if(videos==1||(step&&videos%step==0))snap();
  }
  void snap(){
    char tag[40];sprintf(tag,"/vi-%04d.ppm",videos.load());
    auto f=fopen((dir+tag).c_str(),"wb");
    if(!f)throw std::runtime_error("capture destination");
    fprintf(f,"P6\n640 480\n255\n");
    for(auto v:scaled){fputc(v>>16,f);fputc(v>>8,f);fputc(v,f);}fclose(f);
  }
  u32 word(u32 a){
    auto p=a&0x1fffffff;
    if(p+4>N::rdram.ram.size)return 0;
    auto& l=N::cpu.dcache.lines[p>>4&511];
    if(l.hit(p))return l.words[p>>2&3];
    u32 v;memcpy(&v,N::rdram.ram.data+p,4);return v;
  }
  // POKE=field:hexaddress:value[,...] sets words between fields. The regression
  // tests use it to reach a death or a level exit without playing to one.
  struct Poke {int at;u32 address;int value;};std::vector<Poke> pokes;
  void parsepokes(std::string s){
    std::istringstream line(s);std::string one;
    while(std::getline(line,one,',')){
      Poke p;if(sscanf(one.c_str(),"%d:%x:%d",&p.at,&p.address,&p.value)!=3)throw std::runtime_error("Use POKE=100:80012340:1");
      pokes.push_back(p);
    }
  }
  void poke(){
    for(auto& e:pokes)if(e.at==field){
      auto p=e.address&0x1fffffff;
      auto& l=N::cpu.dcache.lines[p>>4&511];
      if(l.hit(p)){l.words[p>>2&3]=e.value;l.dirty|=0xf<<(p&12);}
      memcpy(N::rdram.ram.data+p,&e.value,4);
    }
  }
  void logframe(){
    std::lock_guard guard(lock);
    fprintf(csv,"%d,%d,%08x,%lld",field,videos.load(),crc,(long long)samples);
    for(auto a:watch)fprintf(csv,",%d",int(word(a)));
    fputc('\n',csv); if(field%20==0)fflush(csv);
  }
};
int main(int argc,char**argv){
  if(argc<5){fprintf(stderr,"runner IMAGE OUTDIR FIELD_COUNT SNAP_INTERVAL [PORT:BEGIN-END:BUTTON+BUTTON...]\n");return 2;}
  setbuf(stdout,nullptr);Front f;ares::platform=&f;f.dir=argv[2];fs::create_directories(f.dir);
  int last=atoi(argv[3]);f.step=atoi(argv[4]);f.pads=opt("PADS",4);
  for(int i=5;i<argc;i++)f.parse(argv[i]);
  f.parsepokes(env("POKE"));
  auto rom=bytes(argv[1]);media::Nintendo64 det;
  auto manifest=det.analyze(rom);print(manifest);auto doc=BML::unserialize(manifest);
  if(!doc||!manifest.find("type: Flash"))return 2;
  for(auto k:{"id","title","region"})f.game->setAttribute(k,doc[{"game/",k}].string());
  f.game->setAttribute("cic",doc["game/board/cic"].string());f.game->append("program.rom",rom);
  std::string save=env("SAVE");std::vector<u8> flash(131072,0xff);
  if(!save.empty()&&fs::exists(save)){flash=bytes(save);if(flash.size()!=131072)return 2;}
  f.game->append("save.flash",flash);
  for(auto file:{"pif.ntsc.rom","pif.pal.rom","pif.sm5.rom"}){
    auto b=bytes(std::string("ares/mia/Firmware/Nintendo 64/")+file);f.sys->append(file,b);
  }
  f.csv=fopen((f.dir+"/state.csv").c_str(),"w");
  if(getenv("RAW"))f.raw=fopen(env("RAW"),"wb");
  if(getenv("PCM"))f.pcm=fopen(env("PCM"),"wb");
  fprintf(f.csv,"field,output,crc32,audio_samples");
  std::ifstream symbols(env("WATCH","f64.sym"));std::string k;unsigned a;
  while(symbols>>k>>std::hex>>a){f.watch.push_back(a);fprintf(f.csv,",%s",k.c_str());}fputc('\n',f.csv);
  N::option("Quality","SD");N::option("Enable GPU acceleration","true");
  N::option("Recompiler","true");N::option("Homebrew Mode","false");
  N::option("Expansion Pak",opt("NO_PAK")?"false":"true");
  ares::Node::System root;
  if(!N::load(root,opt("PAL")?"[Nintendo] Nintendo 64 (PAL)":"[Nintendo] Nintendo 64 (NTSC)"))return 3;
  auto cart=root->find<ares::Node::Port>("Cartridge Slot");cart->allocate();cart->connect();
  for(int i=1;i<=f.pads;i++){
    auto p=root->find<ares::Node::Port>({"Controller Port ",i});auto pad=p->allocate("Gamepad");p->connect();f.indices[pad]=i;
  }
  root->power();
  int inactive=0;
  fprintf(stderr,"ares v148 %d pads, %u bytes RDRAM\n",f.pads,N::rdram.ram.size);
  while(f.field<last){
    root->run();
    if(!N::vulkan.implementation)return 4;
    if(!N::vi.active()){if(++inactive>1000)return 5;continue;}
    f.field++;f.logframe();f.poke();
  }
  root->save();
  if(!save.empty()){
    auto file=f.game->read("save.flash");
    std::ofstream(save,std::ios::binary).write((const char*)file->data(),file->size());
  }
  root->unload();
  fprintf(stderr,"Fields %d outputs %d audio samples %lld peak %d nonzero %lld\n",f.field,f.videos.load(),(long long)f.samples,f.peak,(long long)f.nonzero);
  f.snap();fclose(f.csv);if(f.raw)fclose(f.raw);if(f.pcm)fclose(f.pcm);
  return f.videos?0:6;
}
