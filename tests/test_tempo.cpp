#include "../src/TempoSync.hpp"
#include <cassert>
#include <iostream>
using namespace ciapo;
int main(){Midi m;m.tracks.resize(2);m.tracks[0].events={{0,0xff,0x51,{7,161,32}},{480,0xff,0x51,{9,39,192}}};m.tracks[1].events={{480,0x90,0,{60,90}},{960,0x80,0,{60,0}}};tempo::scale(m,100);assert(m.tempoAt(0)==600000&&m.tempoAt(480)==720000);assert(m.tracks[1].notes().front().start==480);for(double bpm:{80.,104.,120.,150.,175.}){std::vector<double>e(4000);for(int i=0;i<80;i++){int p=std::lround(i*6000/bpm);if(p+1>=int(e.size()))break;e[p]=1;e[p+1]=.4;}auto a=tempo::estimate(e,100);std::cout<<bpm<<" -> "<<a.bpm<<" ("<<a.strength<<")\n";assert(std::abs(a.bpm-bpm)<3||std::abs(a.bpm*2-bpm)<3||std::abs(a.bpm-bpm*2)<3);}assert(tempo::estimate(std::vector<double>(1000,0),100).bpm==0);// Reference tempo anchors preserve the absolute MIDI performance.
audio::TempoClock old(m);auto mapped=sync::follow(m,{{0,0},{2.1,4},{4.0,8}});audio::TempoClock grid(mapped);
assert(fabs(grid.seconds(4)-2.1)<.00001&&fabs(grid.seconds(8)-4)<.00001);
auto on=m.tracks[1].notes().front(),after=mapped.tracks[1].notes().front();assert(fabs(old.seconds((double)on.start/m.ppq)-grid.seconds((double)after.start/m.ppq))<.002);
assert(after.velocity==on.velocity&&after.pitch==on.pitch);
auto map=sync::audioMap(mapped,{{0,0},{2,4},{4,8}});assert(fabs(map.at(2)-2.1)<.0001&&fabs(map.at(4)-4)<.0001);
auto chunks=sync::plan({{0,0,192000}},48000,map);int64_t count=0;for(auto&c:chunks)count+=c.destFrames;assert(count==192000&&chunks.size()==2&&chunks[0].destFrames==100800);
sync::Map linear{{{0,0},{1,1.25}}};auto longer=sync::plan({{.5,120,48000}},48000,linear);assert(longer.size()==1&&longer[0].destFrames==60000&&fabs(longer[0].at-.625)<1e-6);
bool bad=false;try{sync::validateAnchors({{0,0},{1,0}});}catch(...){bad=true;}assert(bad);
std::cout<<"Tempo scale and beat detection passed.\n";}

