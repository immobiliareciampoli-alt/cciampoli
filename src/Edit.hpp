#pragma once
#include "Score.hpp"
namespace ciapo::edit {
inline void sortEvents(Track&t){
    // Note-off before a new note-on of the same pitch at a shared tick.
    std::stable_sort(t.events.begin(),t.events.end(),[](const Event&a,const Event&b){
        if(a.tick!=b.tick)return a.tick<b.tick;
        return (a.off()?0:a.on()?2:1)<(b.off()?0:b.on()?2:1);
    });
}
inline void changeNote(Track&t,size_t index,Tick start,Tick duration,int pitch,int velocity,int channel,bool remove=false){
    auto notes=t.notes();if(index>notes.size())throw std::runtime_error("Nota non trovata");
    if(start<0||duration<1||start>0xfffffff||duration>0xfffffff-start||pitch<0||pitch>127||velocity<1||velocity>127||channel<0||channel>15)throw std::runtime_error("Valori della nota non validi");
    Track next=t;
    if(index<notes.size()){
        auto n=notes[index];size_t a=std::min(n.on,n.off),b=std::max(n.on,n.off);
        next.events.erase(next.events.begin()+b);next.events.erase(next.events.begin()+a);
    }
    if(!remove){
        for(auto&n:next.notes())if(n.pitch==pitch&&n.channel==channel&&n.start<start+duration&&n.end>start)throw std::runtime_error("La nota si sovrappone a un'altra della stessa altezza e canale");
        next.events.push_back({start,(uint8_t)(0x90|channel),0,{(uint8_t)pitch,(uint8_t)velocity}});
        next.events.push_back({start+duration,(uint8_t)(0x80|channel),0,{(uint8_t)pitch,0}});
    }
    // Preserve empty-but-editable tracks after deleting the final sounding note.
    if(!next.musical())next.events.push_back({0,(uint8_t)(0xb0|channel),0,{123,0}});
    sortEvents(next);t=std::move(next);
}
// Keep original channels in the MIDI file; use the track's override only for playback.
inline int noteChannel(const Track&t){auto n=t.notes();if(!n.empty())return n.front().channel;auto c=t.channels();return c.empty()?0:*c.begin()-1;}
inline int soundingChannel(const Track&t,int original){return t.route>=0?t.route&15:std::clamp(original,0,15);}
inline Tick pianoTick(int ppq,double beat,double grid,bool floorCell=false){
    if(!std::isfinite(beat)||ppq<=0)return 0;
    beat=std::max(0.,beat);
    if(grid>0&&std::isfinite(grid)){double cell=beat/grid;beat=(floorCell?floor(cell+1e-8):round(cell))*grid;}
    return std::clamp<Tick>(llround(std::min(beat,0xfffffff/(double)ppq)*ppq),0,0xfffffff);
}
inline bool sameNote(const Note&a,const Note&b){return a.start==b.start&&a.end==b.end&&a.pitch==b.pitch&&a.velocity==b.velocity&&a.channel==b.channel;}
inline int transposedKey(int fifths,int shift){
    int tonic=((7*fifths+shift)%12+12)%12,best=0,cost=99;
    for(int f=-7;f<=7;f++)if(((7*f)%12+12)%12==tonic){
        int score=2*std::abs(f)+((f<0)!=(fifths<0));
        if(score<cost){best=f;cost=score;}
    }
    return best;
}
inline Midi transpose(const Midi&m,int semitones,int selected=-1){
    if(semitones<-24||semitones>24)throw std::runtime_error("Trasposizione fuori gamma");
    Midi out=m;
    for(size_t i=0;i<out.tracks.size();i++){
        auto&t=out.tracks[i];bool melodic=!score::percussion(t)&&(selected<0||selected==(int)i);
        for(auto&e:t.events){
            if(melodic&&e.channel()&&(e.status&15)!=9&&!e.bytes.empty()&&(e.on()||e.off()||(e.status&0xf0)==0xa0)){
                int p=e.bytes[0]+semitones;if(p<0||p>127)throw std::runtime_error("Trasposizione impossibile: altezza MIDI fuori da 0–127");e.bytes[0]=(uint8_t)p;
            }
            if(selected<0&&e.status==0xff&&e.type==0x59&&e.bytes.size()>=2&&(int8_t)e.bytes[0]>=-7&&(int8_t)e.bytes[0]<=7)e.bytes[0]=(uint8_t)(int8_t)transposedKey((int8_t)e.bytes[0],semitones);
        }
    }
    return out;
}
inline double secondsAtTick(const Midi&m,Tick end){
    Tick prev=0;double seconds=0;int tempo=500000;
    for(auto&p:m.tempos()){if(p.first>end)break;seconds+=(double)(p.first-prev)/m.ppq*tempo/1e6;tempo=p.second;prev=p.first;}
    return seconds+(double)(end-prev)/m.ppq*tempo/1e6;
}
inline size_t barAtSeconds(const Midi&m,const std::vector<score::Measure>&bars,double seconds){
    if(bars.empty()||!std::isfinite(seconds)||seconds<0)return bars.size();
    size_t lo=0,hi=bars.size();
    while(lo<hi){size_t mid=(lo+hi)/2;Tick end=llround((long double)(bars[mid].start+bars[mid].len)*m.ppq/score::DIV);if(secondsAtTick(m,end)<=seconds)lo=mid+1;else hi=mid;}
    return lo;
}
}
