#pragma once
#include "Midi.hpp"
namespace ciapo::tempo {
// Preserve relative MIDI tempo changes, including imported accelerandi.
inline void scale(Midi&m,double bpm){
    if(!std::isfinite(bpm)||bpm<20||bpm>300||m.tracks.empty())throw std::runtime_error("Tempo consentito: 20–300 BPM");
    auto old=m.tempos();double ratio=60000000./bpm/old.front().second;
    for(auto&t:m.tracks)t.events.erase(std::remove_if(t.events.begin(),t.events.end(),[](const Event&e){return e.status==0xff&&e.type==0x51;}),t.events.end());
    for(auto [tick,us]:old){int v=(int)std::clamp<double>(std::round(us*ratio),1,16777215);m.tracks.front().events.push_back({tick,0xff,0x51,{(uint8_t)(v>>16),(uint8_t)(v>>8),(uint8_t)v}});}
    std::stable_sort(m.tracks.front().events.begin(),m.tracks.front().events.end(),[](const Event&a,const Event&b){return a.tick<b.tick;});
}
struct Estimate{double bpm=0, strength=0;};
// Positive energy changes, autocorrelation at 50–200 BPM; stable pulses only.
inline Estimate estimate(const std::vector<double>&energy,double hz){
    if(energy.size()<(size_t)(hz*5)||hz<=0)return {};
    std::vector<double>on(energy.size());double sum=0;for(size_t i=1;i<on.size();i++){on[i]=std::max(0.,std::sqrt(std::max(0.,energy[i]))-std::sqrt(std::max(0.,energy[i-1])));sum+=on[i]*on[i];}
    if(sum<1e-10)return {};
    auto raw=on;for(size_t i=2;i+2<on.size();i++)on[i]=.15*raw[i-2]+.5*raw[i-1]+raw[i]+.5*raw[i+1]+.15*raw[i+2];
    int lo=std::max(2,(int)std::floor(hz*60/200)),hi=(int)std::ceil(hz*60/50);std::vector<double>scores(hi+2);
    for(int lag=lo;lag<=hi;lag++){double xy=0,x=0,y=0;for(size_t i=lag;i<on.size();i++){xy+=on[i]*on[i-lag];x+=on[i]*on[i];y+=on[i-lag]*on[i-lag];}if(x*y>1e-18)scores[lag]=xy/std::sqrt(x*y);}
    double best=0;int lag=0;for(int l=lo;l<=hi;l++){double bpm=60*hz/l;double prior=1.-.09*std::abs(std::log2(bpm/118.));double score=scores[l]*prior;if(score>best){best=score;lag=l;}}
    if(!lag||scores[lag]<.15)return {};double delta=0;if(lag>lo&&lag<hi){double a=scores[lag-1],b=scores[lag],c=scores[lag+1],den=a-2*b+c;if(den<-.00001)delta=std::clamp(.5*(a-c)/den,-.5,.5);}
    return {60*hz/(lag+delta),scores[lag]};
}
}
