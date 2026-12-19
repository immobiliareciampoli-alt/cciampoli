#include "../src/Regions.hpp"
#include <cassert>
#include <iostream>
using namespace ciapo;using namespace ciapo::region;
int main(){Track t;t.events={{0,0xc0,0,{1}},{0,0x90,0,{60,90}},{50,0xb0,0,{64,127}},{100,0x80,0,{60,0}},{120,0x90,0,{65,80}},{200,0x80,0,{65,0}}};
assert(split(t,75));assert(t.notes().size()==2&&boundaries(t).size()==3);auto c=copyMidi(t,40,150);assert(c.length==110&&c.notes.size()==2&&c.notes[0].start==0&&c.notes[0].end==60&&c.notes[1].end==110);auto cut=eraseMidi(t,40,150);auto n=cut.notes();assert(n.size()==2&&n[0].end==40&&n[1].start==150);assert(std::any_of(cut.events.begin(),cut.events.end(),[](auto&e){return e.status==0xb0&&e.tick==50;}));auto pasted=pasteMidi(cut,c,200);auto nn=pasted.notes();assert(nn.size()==4&&nn[2].start==200&&nn[2].end==260&&nn[3].end==310);
AudioRegions r={{0,0,48000}};assert(splitAudio(r,.5,48000)&&r.size()==2&&r[1].first==24000);auto ac=copyAudio(r,.25,.75,48000);assert(ac.size()==2&&ac[0].first==12000&&ac[1].count==12000);auto ar=eraseAudio(r,.25,.75,48000);assert(ar.size()==2&&ar[0].count==12000&&ar[1].first==36000);auto p=pasteAudio(ar,ac,.5,1,48000,48000);assert(p.size()==4&&p.back().end(48000)==1.5);validate(p,48000,48000);std::cout<<"Regions: MIDI split boundaries, note-safe cut/copy/paste, unchanged controllers; audio frame-exact non-destructive edit and validation passed.\n";}
