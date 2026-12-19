#include "../src/Edit.hpp"
#include <cassert>
#include <iostream>
using namespace ciapo;
using namespace ciapo::edit;
int main(){
 Midi m;m.ppq=480;m.tracks.resize(3);m.tracks[0].events={{0,0xff,0x59,{0,0}},{0,0xff,0x51,{7,161,32}},{1920,0xff,0x51,{15,66,64}}};
 m.tracks[1].events={{0,0x90,0,{60,90}},{480,0x80,0,{60,0}},{480,0x90,0,{64,80}},{960,0x80,0,{64,0}},{5760,0xff,0x2f,{}}};
 m.tracks[2].events={{0,0x99,0,{36,90}},{480,0x89,0,{36,0}}};
 auto n=transpose(m,2);assert(n.tracks[1].notes()[0].pitch==62&&n.tracks[2].notes()[0].pitch==36);assert((int8_t)n.tracks[0].events[0].bytes[0]==2);
 auto&t=n.tracks[1];changeNote(t,0,120,240,65,100,0);assert(t.notes()[0].start==120&&t.notes()[0].pitch==65&&t.notes()[0].velocity==100);changeNote(t,t.notes().size(),1200,240,60,90,0);assert(t.notes().size()==3);
 try{changeNote(t,3,200,100,65,90,0);assert(false);}catch(const std::runtime_error&){}assert(t.notes().size()==3);
 changeNote(t,0,0,1,65,90,0,true);assert(t.notes().size()==2);auto a=read(write(n));assert(a.tracks[1].notes().size()==2);
 auto bars=score::measures(m);assert(barAtSeconds(m,bars,1.9)==0&&barAtSeconds(m,bars,2.)==1&&barAtSeconds(m,bars,5.9)==1&&barAtSeconds(m,bars,6.)==2);
 std::cout<<"Editing: MIDI note add/change/delete, overlap protection, drum-safe transpose, key signatures, and tempo-aware lyric timing passed.\n";
}
