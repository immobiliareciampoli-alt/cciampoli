#include "../src/AudioTime.hpp"
#include <cassert>
#include <iostream>
using namespace ciapo;using namespace ciapo::audio;
int main(){Midi m;m.tracks.resize(3);m.tracks[0].events={{0,0xff,0x51,{7,161,32}},{1920,0xff,0x51,{15,66,64}}};TempoClock c(m);assert(c.seconds(4)==2&&c.seconds(8)==6&&c.beat(6)==8&&c.beat(1)==2);auto a=segment(2,3,48000,48000);assert(a.startFrame==0&&a.delay==1&&a.count==48000);a=segment(3.5,3,48000,48000);assert(a.startFrame==24000&&a.count==24000&&!a.delay);assert(!segment(4,3,48000,48000).count);assert(segment(0,-.25,48000,48000).startFrame==12000);setAudioEnd(m.tracks[2],2400);assert(m.end()==2400);setAudioEnd(m.tracks[2],960);assert(m.end()==1920);auto n=withoutAudio(m,{2});assert(n.tracks.size()==2);std::cout<<"Audio timeline: tempo changes, offsets, seek frame scheduling, project duration and MIDI separation passed.\n";}
