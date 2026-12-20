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
// Intersect the actual path between two pointer events with a note rectangle.
inline bool strokeRectX(double ax,double ay,double bx,double by,double left,double top,double right,double bottom,double&x){
    if(right<left||bottom<top)return false;double lo=0,hi=1;
    auto clip=[&](double a,double d,double mn,double mx){if(fabs(d)<1e-9)return a>=mn&&a<=mx;double u=(mn-a)/d,v=(mx-a)/d;if(u>v)std::swap(u,v);lo=std::max(lo,u);hi=std::min(hi,v);return lo<=hi;};
    if(!clip(ax,bx-ax,left,right)||!clip(ay,by-ay,top,bottom))return false;
    x=ax+(bx-ax)*(lo+hi)*.5;return true;
}
// Sample a drawn velocity curve at every crossed note-on, even when the mouse
// moves across many notes between pointer events. Near-vertical strokes work too.
inline bool strokeYAtX(double x,double ax,double ay,double bx,double by,double tolerance,double&y){
    if(x<std::min(ax,bx)-tolerance||x>std::max(ax,bx)+tolerance)return false;
    double dx=bx-ax;if(fabs(dx)<1e-9){y=by;return true;}double t=std::clamp((x-ax)/dx,0.,1.);y=ay+t*(by-ay);return true;
}
inline Tick strokeCutTick(const Note&n,int ppq,double beat,double grid){
    if(n.end-n.start<2)return -1;Tick snapped=pianoTick(ppq,beat,grid);if(snapped>n.start&&snapped<n.end)return snapped;
    Tick raw=pianoTick(ppq,beat,0);return raw>n.start&&raw<n.end?raw:-1;
}
inline bool sameNote(const Note&a,const Note&b){return a.start==b.start&&a.end==b.end&&a.pitch==b.pitch&&a.velocity==b.velocity&&a.channel==b.channel;}
// Atomic editing of an arbitrary set of notes, without deleting notes,
// controllers, program changes or pedal data outside the selected set.
inline bool samePlacement(const Note&a,const Note&b){return a.start==b.start&&a.end==b.end&&a.pitch==b.pitch&&a.channel==b.channel;}
inline std::vector<size_t> findNotes(const std::vector<Note>&notes,const std::vector<Note>&wanted){
    std::vector<size_t> result;std::set<size_t> used;
    for(auto&w:wanted){size_t found=notes.size();for(size_t i=0;i<notes.size();i++)if(!used.count(i)&&sameNote(notes[i],w)){if(found==notes.size())found=i;if(notes[i].on==w.on&&notes[i].off==w.off){found=i;break;}}if(found<notes.size()){used.insert(found);result.push_back(found);}}
    std::sort(result.begin(),result.end());return result;
}
inline void replaceNotes(Track&t,const std::vector<size_t>&indices,const std::vector<Note>&replacements){
    auto old=t.notes();std::set<size_t> selected(indices.begin(),indices.end());if(selected.size()!=indices.size())throw std::runtime_error("Selezione duplicata");for(size_t i:selected)if(i>=old.size())throw std::runtime_error("La selezione delle note è cambiata");
    for(auto&n:replacements)if(n.start<0||n.end<=n.start||n.end>0xfffffff||n.pitch<0||n.pitch>127||n.velocity<1||n.velocity>127||n.channel<0||n.channel>15)throw std::runtime_error("Valori MIDI fuori gamma");
    // Velocity-only changes preserve even intentionally overlapping source notes,
    // note-off velocity, event order and release/controller data byte for byte.
    bool velocityOnly=indices.size()==replacements.size();for(size_t j=0;velocityOnly&&j<indices.size();j++)velocityOnly=samePlacement(old[indices[j]],replacements[j]);
    if(velocityOnly){for(size_t j=0;j<indices.size();j++)t.events[old[indices[j]].on].bytes[1]=(uint8_t)replacements[j].velocity;return;}
    std::map<int,std::vector<Note>> occupied;for(size_t i=0;i<old.size();i++)if(!selected.count(i))occupied[old[i].channel*128+old[i].pitch].push_back(old[i]);
    for(auto&n:replacements){auto&lane=occupied[n.channel*128+n.pitch];for(auto&other:lane)if(n.start<other.end&&n.end>other.start)throw std::runtime_error("Operazione annullata: note sovrapposte della stessa altezza/canale. Riduci la durata o cambia destinazione.");lane.push_back(n);}
    Track next=t;std::set<size_t> erased;for(auto i:indices){erased.insert(old[i].on);erased.insert(old[i].off);}
    std::vector<Event> events;events.reserve(next.events.size()+replacements.size()*2);for(size_t j=0;j<next.events.size();j++)if(!erased.count(j))events.push_back(next.events[j]);
    for(auto&n:replacements){Event on{n.start,(uint8_t)(0x90|n.channel),0,{(uint8_t)n.pitch,(uint8_t)n.velocity}},off{n.end,(uint8_t)(0x80|n.channel),0,{(uint8_t)n.pitch,0}};
        // Reuse the release velocity of an edited source note, where available.
        if(erased.count(n.on)&&erased.count(n.off)&&n.on<t.events.size()&&n.off<t.events.size()&&t.events[n.on].on()&&t.events[n.off].off()){off=t.events[n.off];off.tick=n.end;off.status=(uint8_t)((off.status&0xf0)|n.channel);off.bytes[0]=(uint8_t)n.pitch;}
        events.push_back(on);events.push_back(off);
    }
    next.events=std::move(events);if(!next.musical())next.events.push_back({0,0xb0,0,{123,0}});sortEvents(next);t=std::move(next);
}
inline double quantizeBeat(double beat,double grid,double swing){
    if(!std::isfinite(beat)||!std::isfinite(grid)||grid<=0)return beat;swing=std::clamp(swing,.5,.75);double cell=floor(beat/grid),best=0,distance=1e30;
    for(long long k=std::max<long long>(0,(long long)cell-2);k<=(long long)cell+2;k++){double at=(k+(k%2?2*swing-1:0))*grid;double dist=fabs(beat-at);if(dist<distance){distance=dist;best=at;}}return best;
}
inline std::vector<Note> quantizedNotes(const std::vector<Note>&all,const std::vector<size_t>&indices,int ppq,double grid,double strength,double swing,bool duration,bool avoidOverlap){
    if(ppq<=0||grid<=0||!std::isfinite(grid))throw std::runtime_error("Griglia non valida");strength=std::clamp(strength,0.,1.);std::vector<Note> result;std::map<size_t,size_t> indexMap;auto combined=all;
    for(auto i:indices){if(i>=all.size()||indexMap.count(i))throw std::runtime_error("Selezione MIDI non valida");Note n=all[i];Tick len=n.end-n.start;double target=quantizeBeat((double)n.start/ppq,grid,swing)*ppq;n.start=std::clamp<Tick>(llround(n.start+(target-n.start)*strength),0,0xffffffe);
        if(duration){double newLen=std::max(grid,round(len/(grid*ppq))*grid)*ppq;len=std::max<Tick>(1,llround(len+(newLen-len)*strength));}n.end=std::min<Tick>(0xfffffff,n.start+len);indexMap[i]=result.size();result.push_back(n);combined[i]=n;}
    if(avoidOverlap){std::map<int,std::vector<size_t>> lanes;for(size_t i=0;i<combined.size();i++)lanes[combined[i].channel*128+combined[i].pitch].push_back(i);
        for(auto&entry:lanes){auto&lane=entry.second;std::stable_sort(lane.begin(),lane.end(),[&](size_t a,size_t b){return combined[a].start<combined[b].start;});for(size_t j=1;j<lane.size();j++){auto a=lane[j-1],b=lane[j];auto f=indexMap.find(a);if(f!=indexMap.end()&&combined[a].start<combined[b].start&&combined[a].end>combined[b].start){combined[a].end=combined[b].start;result[f->second].end=combined[b].start;}}}}
    return result;
}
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

