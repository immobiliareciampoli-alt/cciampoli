#pragma once
#include "Edit.hpp"
#include "AudioTime.hpp"
namespace ciapo::region {
inline bool boundary(const Event&e){static const Bytes tag={'C','I','A','P','O','_','S','P','L','I','T'};return e.status==0xff&&e.type==6&&e.bytes==tag;}
inline Tick trackEnd(const Track&t){Tick z=0;for(auto&e:t.events)z=std::max(z,e.tick);return z;}
inline std::vector<Tick> boundaries(const Track&t,Tick minimum=0){
    std::set<Tick>b{0,std::max<Tick>(minimum,trackEnd(t))};for(auto&e:t.events)if(boundary(e)&&e.tick>0&&e.tick<trackEnd(t))b.insert(e.tick);return {b.begin(),b.end()};
}
inline bool split(Track&t,Tick at){
    if(at<=0||at>=trackEnd(t))return false;
    for(auto&e:t.events)if(boundary(e)&&e.tick==at)return false;
    t.events.push_back({at,0xff,6,{'C','I','A','P','O','_','S','P','L','I','T'}});edit::sortEvents(t);return true;
}
inline void addNote(Track&t,const Note&n,Tick a,Tick b){
    if(b<=a)return;t.events.push_back({a,(uint8_t)(0x90|n.channel),0,{(uint8_t)n.pitch,(uint8_t)n.velocity}});t.events.push_back({b,(uint8_t)(0x80|n.channel),0,{(uint8_t)n.pitch,0}});
}
struct MidiSlice {Tick length=0;std::vector<Note> notes;std::vector<Tick> splits;};
inline MidiSlice copyMidi(const Track&t,Tick a,Tick b){
    if(a<0||b<=a)throw std::runtime_error("Selezione non valida");MidiSlice s;s.length=b-a;
    for(auto n:t.notes())if(n.end>a&&n.start<b){n.start=std::max(n.start,a)-a;n.end=std::min(n.end,b)-a;s.notes.push_back(n);}
    for(auto&e:t.events)if(boundary(e)&&e.tick>a&&e.tick<b)s.splits.push_back(e.tick-a);return s;
}
inline Track eraseMidi(Track t,Tick a,Tick b){
    if(a<0||b<=a)throw std::runtime_error("Selezione non valida");
    // Preserve all unpaired events and controller, program and tempo data.
    std::set<size_t>remove;std::vector<Note> fragments;for(auto n:t.notes())if(n.end>a&&n.start<b){remove.insert(n.on);remove.insert(n.off);if(n.start<a){Note left=n;left.end=a;fragments.push_back(left);}if(n.end>b){Note right=n;right.start=b;fragments.push_back(right);}}
    std::vector<Event>keep;keep.reserve(t.events.size());for(size_t i=0;i<t.events.size();i++)if(!remove.count(i)&&!(boundary(t.events[i])&&t.events[i].tick>a&&t.events[i].tick<b))keep.push_back(std::move(t.events[i]));t.events=std::move(keep);
    for(auto&n:fragments)addNote(t,n,n.start,n.end);if(!t.musical())t.events.push_back({0,0xb0,0,{123,0}});split(t,a);split(t,b);edit::sortEvents(t);return t;
}
inline Track pasteMidi(Track t,const MidiSlice&s,Tick at){
    if(at<0||s.length<=0||at+s.length>0xfffffff)throw std::runtime_error("Posizione di incolla fuori intervallo");
    t=eraseMidi(std::move(t),at,at+s.length);for(auto&n:s.notes)addNote(t,n,at+n.start,at+n.end);
    // Retain an explicit region end, including trailing silence.
    Tick end=std::max(trackEnd(t),at+s.length);audio::setAudioEnd(t,end);split(t,at);split(t,at+s.length);for(Tick x:s.splits)split(t,at+x);edit::sortEvents(t);return t;
}
struct AudioRegion{double at=0;int64_t first=0,count=0;double end(double rate)const{return at+count/rate;}};
using AudioRegions=std::vector<AudioRegion>;
inline void validate(AudioRegions&r,int64_t fileFrames,double rate){
    if(r.size()>4096||rate<=0)throw std::runtime_error("Troppe regioni audio");
    std::sort(r.begin(),r.end(),[](auto&a,auto&b){return a.at<b.at;});double previous=-1e30;for(auto&x:r){if(!std::isfinite(x.at)||x.at<-7200||x.at>7200||x.first<0||x.count<=0||x.first>fileFrames||x.count>fileFrames-x.first||x.at<previous-.51/rate||x.end(rate)>14400)throw std::runtime_error("Regioni audio non valide o sovrapposte");previous=x.end(rate);}
}
inline int64_t frameAt(const AudioRegion&r,double time,double rate){return std::clamp<int64_t>(llround((time-r.at)*rate),0,r.count);}
inline bool splitAudio(AudioRegions&r,double time,double rate){
    for(size_t i=0;i<r.size();i++){auto v=r[i];int64_t n=frameAt(v,time,rate);if(n>0&&n<v.count){if(r.size()>=4096)throw std::runtime_error("Limite regioni audio");r[i].count=n;r.insert(r.begin()+i+1,{v.at+n/rate,v.first+n,v.count-n});return true;}}return false;
}
inline AudioRegions copyAudio(const AudioRegions&r,double a,double b,double rate){
    if(!std::isfinite(a)||!std::isfinite(b)||b<=a)throw std::runtime_error("Selezione non valida");AudioRegions out;
    for(auto&v:r){auto x=frameAt(v,a,rate),y=frameAt(v,b,rate);if(y>x)out.push_back({v.at+x/rate-a,v.first+x,y-x});}return out;
}
inline AudioRegions eraseAudio(const AudioRegions&r,double a,double b,double rate){
    if(b<=a)throw std::runtime_error("Selezione non valida");AudioRegions out;
    for(auto&v:r){auto x=frameAt(v,a,rate),y=frameAt(v,b,rate);if(y<=x){out.push_back(v);continue;}if(x)out.push_back({v.at,v.first,x});if(y<v.count)out.push_back({v.at+y/rate,v.first+y,v.count-y});}return out;
}
inline AudioRegions pasteAudio(const AudioRegions&r,const AudioRegions&clip,double length,double at,double rate,int64_t frames){
    if(length<=0||at<0||!std::isfinite(at))throw std::runtime_error("Posizione di incolla non valida");auto out=eraseAudio(r,at,at+length,rate);for(auto v:clip){v.at+=at;out.push_back(v);}validate(out,frames,rate);return out;
}
}
