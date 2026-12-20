#include "../Source/DrumEngine.h"
#include <iostream>
#include <fstream>
#include <iterator>
#include <stdexcept>
void check(bool good,const char* msg){if(!good)throw std::runtime_error(msg);}
int main(int argc,char** argv){
 if(argc!=2){std::cerr<<"Usage: ciapo_engine_test <drumbank.bin>\n";return 2;}
 std::ifstream in(argv[1],std::ios::binary);
 std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)),{});
 check(bytes.size()>1000000,"sample bank missing or empty");
 ciapo::Engine e;std::array<float,ciapo::lanes> levels;levels.fill(1);
 check(!e.prepare(48000,bytes.data(),12),"reject truncated data");
 for(double sr:{44100.,48000.,96000.}){
  check(e.prepare(sr,bytes.data(),bytes.size()),"sample bank failed to load");
  for(int k=0;k<2;k++)for(int l=0;l<ciapo::lanes;l++){
   float peaks[2]{};
   for(int v=0;v<2;v++){
    e.reset();e.trigger(k,l,v?.9f:.25f);
    double sum=0;
    for(int i=0;i<int(sr*1.35);i++){
     float a,b;e.tick(a,b,levels,.85f,.1f);
     check(std::isfinite(a)&&std::isfinite(b),"non-finite sample");
     check(std::abs(a)<=1&&std::abs(b)<=1,"clipped");
     peaks[v]=std::max({peaks[v],std::abs(a),std::abs(b)});sum+=a*a+b*b;
    }
    check(peaks[v]>.02f&&sum>0,"silent instrument");
   }
   check(peaks[1]>peaks[0],"velocity layer not increasing");
   if(sr==48000)std::cout<<k<<" "<<ciapo::names[l]<<" peaks "<<peaks[0]<<" / "<<peaks[1]<<"\n";
  }
 }
 for(float swing:{0.f,.5f,1.f})for(float human:{0.f,.5f,1.f}){
  constexpr double q=120.0/60/44100;int count=0;int64_t prev=-1;
  for(int sample=0;sample<88200;sample+=257){
   int n=std::min(257,88200-sample);ciapo::Hit hits[64];
   int h=ciapo::collectHits(sample*q,(sample+n)*q,q,n,swing,human,hits,64);
   for(int i=0;i<h;i++){check(hits[i].offset>=0&&hits[i].offset<n,"step outside audio block");check(hits[i].step==prev+1,"step skipped or duplicated");prev=hits[i].step;++count;}
  }
  check(count==16,"wrong step count");
 }
 check(ciapo::laneForNote(36)==0&&ciapo::laneForNote(46)==4&&ciapo::laneForNote(37)==2&&ciapo::laneForNote(61)==-1,"GM notes");
 std::cout<<"Acoustic sample engine tests passed (44.1/48/96 kHz), all 16 instruments and sequencer.\n";
}
