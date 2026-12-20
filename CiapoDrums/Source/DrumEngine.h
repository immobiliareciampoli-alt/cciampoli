#pragma once
#include <array>
#include <vector>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <cstring>

namespace ciapo {
constexpr int lanes=8,steps=16,kits=2,layers=3,variants=2;
constexpr const char* names[lanes]={"Kick","Snare","Rim Click","Closed Hat","Half Hat","Low Tom","High Tom","Crash"};
constexpr int notes[lanes]={36,38,37,42,46,45,50,49};
constexpr int patterns[kits][lanes]={
 {0x0841,0x1000,0x0010,0x1555,0x4000,0,0,0},
 {0x0509,0x1010,0,0x1515,0x4040,0,0,0}
};
constexpr float kitGain[kits][lanes]={
 {1.f,.90f,.93f,.58f,.49f,.82f,.77f,.35f},
 {1.f,.99f,.80f,.73f,.60f,.92f,.92f,.58f}
};
inline int laneForNote(int n){
 switch(n){
  case 35:case 36:return 0; case 38:case 40:return 1;case 37:case 39:return 2;
  case 42:case 44:return 3;case 46:return 4;
  case 41:case 43:case 45:return 5;case 47:case 48:case 50:return 6;
  case 49:case 51:case 52:case 53:case 55:case 57:case 59:return 7;
  default:return -1;
 }
}
inline float clamp(float x,float a,float b){return std::max(a,std::min(b,x));}
inline uint32_t hash(uint32_t x){x^=x>>16;x*=0x7feb352dU;x^=x>>15;x*=0x846ca68bU;return x^(x>>16);}
inline float random01(uint32_t x){return float(hash(x)&0xffffffU)/16777215.f;}
inline double stepPPQ(int64_t s,float swing,float human){
 double shift=(s%2!=0 ? .125*swing : 0.);
 const double loose=.024*human*random01(uint32_t(s)^0xAA1347U);
 return double(s)*.25+shift+loose;
}
inline int stepIndex(int64_t s){return int((s%16+16)%16);}
struct Hit{int offset;int64_t step;};
inline int collectHits(double start,double end,double qPerSample,int n,float swing,float human,Hit* out,int capacity){
 if(!(qPerSample>0)||n<=0)return 0;
 int count=0;int64_t first=(int64_t)std::floor(start*4)-1,last=(int64_t)std::ceil(end*4);
 for(auto s=first;s<=last&&count<capacity;++s){
  double q=stepPPQ(s,swing,human);
  if(q>=start-1e-10&&q<end-1e-10){
   int offset=std::max(0,std::min(n-1,(int)std::floor((q-start)/qPerSample+1e-8)));
   out[count++]={offset,s};
  }
 }
 return count;
}
struct Sample{std::vector<float> l,r;};
class Engine{
 struct Voice{const Sample* sound=nullptr;size_t pos=0;float gain=0,fade=1;int lane=-1;bool choke=false;};
 using Row=std::array<Sample,variants>;
 std::array<std::array<std::array<Row,layers>,lanes>,kits> bank;
 std::array<Voice,64> voices{};
 uint32_t counters[kits][lanes][layers]{};
 std::vector<float> roomL,roomR;size_t roomPos=0,victim=0;
 float sr=48000,chokeCoef=.998f;bool ready=false;
 static uint32_t readU32(const uint8_t*& p){
  uint32_t v=uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);p+=4;return v;
 }
 static float pcm(const uint8_t* p){
  int value=int(p[0])+(int(p[1])<<8);if(value>=32768)value-=65536;return float(value)/32768.f;
 }
 bool readBank(const void* data,size_t bytes){
  if(data==nullptr||bytes<12)return false;
  auto p=static_cast<const uint8_t*>(data);const auto* end=p+bytes;
  if(std::memcmp(p,"CD02",4)!=0)return false;p+=4;
  const auto nativeRate=readU32(p),count=readU32(p);
  if(nativeRate!=48000||count<48||count>96)return false;
  for(auto& k:bank)for(auto& l:k)for(auto& row:l)for(auto& s:row){s.l.clear();s.r.clear();}
  const double ratio=double(nativeRate)/sr;
  for(uint32_t i=0;i<count;++i){
   if(size_t(end-p)<20)return false;
   auto k=readU32(p),l=readU32(p),layer=readU32(p),rr=readU32(p),n=readU32(p);
   if(k>=kits||l>=lanes||layer>=layers||rr>=variants||n==0||n>nativeRate*8||size_t(end-p)<size_t(n)*4)return false;
   auto& sample=bank[k][l][layer][rr];if(!sample.l.empty())return false;
   size_t frames=size_t(std::ceil(n/ratio));sample.l.resize(frames);sample.r.resize(frames);
   for(size_t j=0;j<frames;++j){
    double t=j*ratio;size_t a=std::min(size_t(t),size_t(n-1)),b=std::min(a+1,size_t(n-1));float f=float(t-a);
    float al=pcm(p+4*a),bl=pcm(p+4*b),ar=pcm(p+4*a+2),br=pcm(p+4*b+2);
    sample.l[j]=al+(bl-al)*f;sample.r[j]=ar+(br-ar)*f;
   }
   p+=size_t(n)*4;
  }
  if(p!=end)return false;
  for(const auto& k:bank)for(const auto& l:k)for(const auto& row:l)if(row[0].l.empty())return false;
  return true;
 }
public:
 bool prepare(double rate,const void* bytes,size_t size){
  sr=float(std::max(8000.0,std::min(rate,384000.0)));chokeCoef=std::exp(-1.f/(sr*.009f));
  reset();ready=readBank(bytes,size);roomL.assign(size_t(sr*.080f)+1,0);roomR.assign(roomL.size(),0);reset();return ready;
 }
 bool isReady()const{return ready;}
 void reset(){
  for(auto& v:voices)v={};
  std::fill(roomL.begin(),roomL.end(),0);std::fill(roomR.begin(),roomR.end(),0);
  std::memset(counters,0,sizeof(counters));roomPos=0;victim=0;
 }
 void trigger(int kit,int lane,float velocity){
  if(!ready||lane<0||lane>=lanes||kit<0||kit>=kits||velocity<=0)return;
  if(lane==3||lane==4)for(auto& v:voices)if(v.lane==4&&v.sound)v.choke=true;
  const float midi=velocity*127.f;const int layer=midi<53?0:midi<91?1:2;
  auto& row=bank[kit][lane][layer];auto& counter=counters[kit][lane][layer];
  int rr=row[1].l.empty()?0:int(counter++%2);const auto& sample=row[rr];
  Voice* slot=nullptr;for(auto& v:voices)if(!v.sound){slot=&v;break;}if(!slot)slot=&voices[victim++%voices.size()];
  const float center[]={36,72,110};
  float dynamics=std::pow(clamp(midi/center[layer],.025f,1.65f),.48f);
  *slot={&sample,0,dynamics*kitGain[kit][lane],1.f,lane,false};
 }
 void tick(float& l,float& r,const std::array<float,lanes>& lev,float master,float room){
  l=r=0;
  for(auto& v:voices){
   if(!v.sound)continue;
   if(v.pos>=v.sound->l.size()||v.fade<.002f){v.sound=nullptr;continue;}
   if(v.choke)v.fade*=chokeCoef;
   float gain=v.gain*v.fade*lev[v.lane];
   l+=v.sound->l[v.pos]*gain;r+=v.sound->r[v.pos]*gain;++v.pos;
  }
  if(!roomL.empty()){
   const size_t n=roomL.size();size_t a=(roomPos+n-size_t(sr*.031f))%n,b=(roomPos+n-size_t(sr*.047f))%n;
   float dl=roomL[a],dr=roomR[b];
   roomL[roomPos]=l+dr*.29f;roomR[roomPos]=r+dl*.29f;
   roomPos=(roomPos+1)%n;l+=room*.22f*dl;r+=room*.22f*dr;
  }
  // Controlled, transparent saturation only when multiple hits overlap.
  float gain=master*1.35f;l=std::tanh(l*gain);r=std::tanh(r*gain);
 }
};
} // namespace ciapo
