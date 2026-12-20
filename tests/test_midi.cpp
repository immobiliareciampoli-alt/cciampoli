#include "../src/ExportTracks.hpp"
#include "../src/Midi.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace ciapo;
int main(){
    Midi a; a.tracks.resize(3);
    a.tracks[0].events={{0,0xff,0x51,{7,161,32}},{960,0xff,0x51,{6,26,128}},{1920,0xff,0x2f,{}}};
    a.tracks[1].events={{0,0xff,3,{'P','i','a','n','o'}},{0,0x90,0,{60,70}},{0,0x90,0,{64,80}},{100,0x90,0,{24,90}},{110,0x80,0,{24,0}},{240,0xb0,0,{64,127}},{460,0x80,0,{60,0}},{460,0x90,0,{64,0}},{480,0x90,0,{60,70}},{900,0x80,0,{60,0}},{920,0xb0,0,{64,0}}};
    a.tracks[2].events={{0,0xff,3,{'S','t','r','i','n','g','s'}},{480,0x91,0,{67,90}},{1800,0x81,0,{67,0}}};
    auto raw=write(a); auto r=read(raw);assert(r.tracks.size()==3&&r.ppq==480);assert(r.tracks[1].notes().size()==4);assert(r.tempoAt(1000)==400000);
    auto original=write(r);auto h=humanize(r,{12,8,7,36,17});auto b=write(h);assert(b!=original);assert(write(humanize(r,{12,8,7,36,17}))==b);assert(write(r)==original);
    auto h2=read(b);assert(h2.tracks[1].notes().size()==4);assert(h2.tempos()==r.tempos());
    for(const auto&n:h2.tracks[1].notes()){assert(n.end>n.start);assert(n.velocity>0&&n.velocity<=127);if(n.pitch==24){assert(n.start==100&&n.end==110&&n.velocity==90);}}
    h.tracks[1].route=6;auto routed=read(write(h));assert(routed.tracks[1].channels()==std::set<int>{7});
    h.tracks[1].muted=true;auto muted=read(write(h,true));assert(muted.tracks[1].notes().empty());assert(read(write(h)).tracks[1].notes().size()==4);
    // format 0 running status and velocity-zero note off
    Bytes f={0x4d,0x54,0x68,0x64,0,0,0,6,0,0,0,1,1,0xe0,0x4d,0x54,0x72,0x6b,0,0,0,15,0,0x90,60,80,0,64,90,0x81,0x70,60,0,0,64,0,0,0xff,0x2f,0};
    f[21]=18;auto f0=read(f);assert(f0.format==0&&f0.tracks[0].notes().size()==2);
    bool invalid=false;try{read(Bytes{1,2});}catch(...){invalid=true;}assert(invalid);
    auto seq=sequencerMidi(r);assert(seq.tracks.size()==3&&seq.tracks[0].notes().empty());
    assert(seq.tracks[1].notes().size()==4&&seq.tracks[2].notes().size()==1);
    auto single=read(write(sequencerMidi(r,2)));assert(single.tracks.size()==2&&single.tracks[1].notes().size()==1&&single.tempos()==r.tempos());
    Midi imported=r;imported.ppq=960;auto merged=r;auto count=appendMidi(merged,imported,"Imported");
    assert(count==2&&merged.tracks.size()==5&&merged.ppq==r.ppq&&merged.tempos()==r.tempos());
    assert(merged.tracks[4].notes()[0].start==240);
    auto ordered=exporting::orderedSelection({2,1,7},{1,2});assert((ordered==std::vector<size_t>{2,1}));
    auto chosen=exporting::midiTracks(r,{2,1},{});assert(chosen.tracks.size()==3&&chosen.tracks[1].notes().size()==1&&chosen.tempos()==r.tempos());
    auto noAudio=exporting::midiTracks(r,{2,1},{2});assert(noAudio.tracks.size()==2&&noAudio.tracks[1].notes().size()==4);
    assert(exporting::renderTrack(2,true,false,true,{2},false));assert(!exporting::renderTrack(1,false,true,true,{2},false));assert(!exporting::renderTrack(2,true,false,true,{},true));
    std::cout<<"MIDI roundtrip, running status, tempo, note pairing, deterministic humanize, keyswitch, channel routing and mute checks passed.\n";
    if (std::getenv("CIAPO_WRITE_DEMO")) {std::ofstream o("Demo.mid",std::ios::binary);o.write((char*)raw.data(),raw.size());}
}

