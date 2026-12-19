#pragma once
#include "Midi.hpp"
namespace ciapo::audio {
struct TempoClock {
    int ppq;std::vector<std::pair<Tick,int>> tempos;
    explicit TempoClock(const Midi&m):ppq(m.ppq),tempos(m.tempos()){}
    double seconds(double beat)const{double end=std::max(0.,beat*ppq),prev=0,out=0;int t=500000;for(auto&p:tempos){if(p.first>end)break;out+=(p.first-prev)/ppq*t/1e6;prev=p.first;t=p.second;}return out+(end-prev)/ppq*t/1e6;}
    double beat(double seconds)const{if(!std::isfinite(seconds)||seconds<=0)return 0;double tick=0,left=seconds;int t=500000;for(auto&p:tempos){double step=(p.first-tick)/ppq*t/1e6;if(left<step)return (tick+left*1e6/t*ppq)/ppq;left-=step;tick=p.first;t=p.second;}return tick/ppq+left*1e6/t;}
};
struct Segment {int64_t startFrame=0,count=0;double delay=0;};
inline Segment segment(double cursor,double clipAt,int64_t frames,double rate){
    if(rate<=0||frames<=0||!std::isfinite(cursor)||!std::isfinite(clipAt))return {};
    double relative=cursor-clipAt;if(relative>=frames/rate)return {};
    int64_t start=relative>0?std::min(frames,(int64_t)std::llround(relative*rate)):0;
    return {start,frames-start,std::max(0.,-relative)};
}
inline void setAudioEnd(Track&t,Tick end){t.events.erase(std::remove_if(t.events.begin(),t.events.end(),[](auto&e){return e.status==0xff&&e.type==0x2f;}),t.events.end());t.events.push_back({std::max<Tick>(1,end),0xff,0x2f,{}});}
inline Midi withoutAudio(const Midi&m,const std::set<size_t>&keys){Midi out=m;out.tracks.clear();for(size_t i=0;i<m.tracks.size();i++)if(!keys.count(i))out.tracks.push_back(m.tracks[i]);out.format=out.tracks.size()==1?0:1;return out;}
}
