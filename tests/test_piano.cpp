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
    Track group;group.events={{0,0xb0,0,{64,127}},{19,0x90,0,{60,42}},{139,0x80,0,{60,11}},{57,0x90,0,{64,101}},{177,0x80,0,{64,17}},{503,0x90,0,{67,76}},{623,0x80,0,{67,9}}};edit::sortEvents(group);auto before=group.notes();
    auto altered=std::vector<Note>{before[0],before[2]};altered[0].velocity=33;altered[1].velocity=98;edit::replaceNotes(group,{0,2},altered);auto after=group.notes();assert(after[0].velocity==33&&after[1].velocity==101&&after[2].velocity==98);assert(group.events[after[0].off].bytes[1]==11);
    auto q=edit::quantizedNotes(after,{0,2},480,.25,.5,.5,false,false);assert(q[0].start==10&&q[0].end-q[0].start==120&&q[1].start==492&&q[1].velocity==98);edit::replaceNotes(group,{0,2},q);assert(group.notes()[1].start==57);
    auto current=group.notes();auto split=current[0];auto second=split;split.end=split.start+40;second.start=split.end;edit::replaceNotes(group,{0},{split,second});assert(group.notes().size()==4);assert(group.notes()[0].end==group.notes()[1].start);
    assert(fabs(edit::quantizeBeat(.30,.25,.6)-.30)<.001);assert(fabs(edit::quantizeBeat(.34,1./3.,.5)-1./3.)<.001);
    auto copy=group.notes();auto n=copy.front();n.start+=1000;n.end+=1000;edit::replaceNotes(group,{}, {n});assert(group.notes().size()==5);edit::replaceNotes(group,{0,2},{});assert(group.notes().size()==3);
    bool pedal=false;for(auto&e:group.events)if(e.status==0xb0&&e.bytes==Bytes{64,127})pedal=true;assert(pedal);
    double x=0,y=0;
    assert(edit::strokeRectX(0,0,100,100,20,20,40,40,x)&&fabs(x-30)<.001);
    assert(edit::strokeRectX(30,0,30,100,20,20,40,40,x)&&fabs(x-30)<.001);
    assert(!edit::strokeRectX(1,0,1,100,20,20,40,40,x));
    assert(edit::strokeYAtX(25,0,10,100,110,0,y)&&fabs(y-35)<.001);
    assert(edit::strokeYAtX(75,100,110,0,10,0,y)&&fabs(y-85)<.001);
    assert(!edit::strokeYAtX(130,100,110,0,10,3,y));
    Note shortNote{0,0,120,240,60,90,0};
    assert(edit::strokeCutTick(shortNote,480,.375,.25)==180);
    assert(edit::strokeCutTick(shortNote,480,.25,.25)==-1);
    std::cout<<"Piano core: free/grid insertion, move, pitch, resize, delete, routing, controllers and MIDI roundtrip passed.\n";
}

