#include "../src/Edit.hpp"
#include <cassert>
#include <iostream>
using namespace ciapo;
int main(){
    Track t;t.events={{0,0xff,3,{'P','i','a','n','o'}},{0,0xc3,0,{1}},{0,0x93,0,{60,87}},{480,0x83,0,{60,0}},{240,0xb3,0,{64,127}}};edit::sortEvents(t);
    assert(edit::noteChannel(t)==3);assert(edit::soundingChannel(t,3)==3);t.route=7;assert(edit::soundingChannel(t,3)==7);
    assert(edit::pianoTick(480,1.31,.25,true)==600);assert(edit::pianoTick(480,1.31,.25)==600);assert(edit::pianoTick(480,1.31,0)==629);
    Track orig=t;edit::changeNote(t,t.notes().size(),600,120,67,90,edit::noteChannel(t));assert(t.notes().size()==2);
    auto inserted=t.notes()[1];assert(inserted.start==600&&inserted.pitch==67&&inserted.channel==3);
    edit::changeNote(t,1,669,120,69,inserted.velocity,inserted.channel);auto moved=t.notes()[1];
    assert(moved.start==669&&moved.end==789&&moved.pitch==69&&moved.velocity==90&&moved.channel==3);
    assert(edit::sameNote(t.notes()[0],orig.notes()[0]));assert(t.events.size()==orig.events.size()+2);
    bool controller=false;for(auto&e:t.events)if(e.status==0xb3&&e.bytes==Bytes{64,127})controller=true;assert(controller);
    edit::changeNote(t,1,669,360,69,90,3);assert(t.notes()[1].end==1029);
    edit::changeNote(t,1,669,360,69,90,3,true);assert(t.notes().size()==1&&edit::sameNote(t.notes()[0],orig.notes()[0]));
    bool rejected=false;try{edit::changeNote(t,t.notes().size(),120,120,60,90,3);}catch(const std::exception&){rejected=true;}assert(rejected&&t.notes().size()==1);
    Midi m;m.tracks={t};m.tracks[0].route=-1;auto round=read(write(m));assert(edit::sameNote(round.tracks[0].notes()[0],orig.notes()[0]));
    std::cout<<"Piano core: free/grid insertion, move, pitch, resize, delete, routing, controllers and MIDI roundtrip passed.\n";
}
