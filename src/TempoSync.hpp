#pragma once
#include "Tempo.hpp"
#include "Regions.hpp"
namespace ciapo::sync {
struct Anchor{double second=0,beat=0;}; // absolute seconds -> zero-based quarter beat
inline std::vector<Anchor> validateAnchors(std::vector<Anchor> a){
    if(a.size()<2||a.size()>256)throw std::runtime_error("Servono 2–256 punti di sincronizzazione");
    for(auto&p:a)if(!std::isfinite(p.second)||!std::isfinite(p.beat)||fabs(p.second)>7200||p.beat<0||p.beat>500000)throw std::runtime_error("Punto di sincronizzazione fuori gamma");
    std::sort(a.begin(),a.end(),[](auto&x,auto&y){return x.second<y.second;});
    for(size_t i=1;i<a.size();i++){double dt=a[i].second-a[i-1].second,db=a[i].beat-a[i-1].beat;if(dt<.001||db<=0)throw std::runtime_error("Secondi e beat devono crescere, senza punti duplicati");double bpm=60*db/dt;if(bpm<20||bpm>300)throw std::runtime_error("I punti definiscono un tempo fuori gamma (20–300 BPM)");}return a;
}
struct Map{
    std::vector<std::pair<double,double>> points;
    double at(double x)const{
        if(points.size()<2)throw std::runtime_error("Mappa tempo incompleta");
        auto it=std::upper_bound(points.begin(),points.end(),x,[](double v,const auto&p){return v<p.first;});
        size_t j=it==points.begin()?1:std::min<size_t>(points.size()-1,it-points.begin());auto a=points[j-1],b=points[j];return a.second+(x-a.first)*(b.second-a.second)/(b.first-a.first);
    }
    Map inverse()const{Map out;for(auto p:points)out.points.push_back({p.second,p.first});return out;}
};
inline double signedSeconds(const audio::TempoClock&clock,double beat){return beat<0?beat*clock.tempos.front().second/1e6:clock.seconds(beat);}
inline Map audioMap(const Midi&m,const std::vector<Anchor>&input){
    auto a=validateAnchors(input);Map beats;for(auto p:a)beats.points.push_back({p.second,p.beat});auto inverse=beats.inverse();
    std::set<double> knots;for(auto&p:beats.points)knots.insert(p.first);
    audio::TempoClock clock(m);for(auto t:clock.tempos)knots.insert(inverse.at((double)t.first/m.ppq));
    Map result;for(double x:knots){if(!result.points.empty()&&fabs(x-result.points.back().first)<1e-8)continue;result.points.push_back({x,signedSeconds(clock,beats.at(x))});}
    // remove duplicate source positions from rounding, ensure a positive map.
    for(size_t i=1;i<result.points.size();i++)if(result.points[i].first<=result.points[i-1].first||result.points[i].second<=result.points[i-1].second)throw std::runtime_error("Mappa audio non crescente");return result;
}
struct Chunk{int64_t first,count,destFrames;double at;};
inline std::vector<Chunk> plan(const region::AudioRegions&regions,double rate,const Map&map){
    if(rate<=0)throw std::runtime_error("Frequenza audio non valida");std::vector<Chunk> result;
    for(auto&r:regions){
        std::set<int64_t> cuts{0,r.count};for(size_t j=1;j+1<map.points.size();j++){auto p=map.points[j],l=map.points[j-1],z=map.points[j+1];double before=(p.second-l.second)/(p.first-l.first),after=(z.second-p.second)/(z.first-p.first);if(fabs(before-after)<1e-8)continue;auto offset=(int64_t)llround((p.first-r.at)*rate);if(offset>0&&offset<r.count)cuts.insert(offset);}
        for(auto it=std::next(cuts.begin());it!=cuts.end();++it){int64_t x=*std::prev(it),y=*it;double a=map.at(r.at+x/rate),b=map.at(r.at+y/rate);if(!std::isfinite(a)||!std::isfinite(b)||a<-7200||a>7200||b>14400)throw std::runtime_error("Sincro audio fuori intervallo");int64_t first=llround(a*rate),end=llround(b*rate),dest=end-first;
            if(dest<=0)throw std::runtime_error("Regione audio troppo corta dopo il sincronismo");double speed=(double)(y-x)/dest;if(speed<.5||speed>2)throw std::runtime_error("Rapporto audio oltre 0,5×–2×: usa valori di BPM più vicini");result.push_back({r.first+x,y-x,dest,first/rate});
        }
    }return result;
}
// Make the project click follow the performed beats, preserving absolute
// performance times of the MIDI channel events (within one MIDI tick).
inline Midi follow(const Midi&old,const std::vector<Anchor>&input){
    auto a=validateAnchors(input);if(fabs(a.front().second)>.0005||fabs(a.front().beat)>.0001)throw std::runtime_error("La mappa del metronomo deve iniziare con 0 secondi / beat 1");
    Midi out=old;for(auto&t:out.tracks)t.events.erase(std::remove_if(t.events.begin(),t.events.end(),[](auto&e){return e.status==0xff&&e.type==0x51;}),t.events.end());
    if(out.tracks.empty())throw std::runtime_error("Progetto vuoto");
    for(size_t i=1;i<a.size();i++){
        Tick tk=llround(a[i-1].beat*out.ppq),next=llround(a[i].beat*out.ppq);if(next<=tk)throw std::runtime_error("Punti tempo troppo vicini");
        int us=(int)llround(1e6*(a[i].second-a[i-1].second)*out.ppq/(next-tk));
        out.tracks[0].events.push_back({tk,0xff,0x51,{(uint8_t)(us>>16),(uint8_t)(us>>8),(uint8_t)us}});
    }
    audio::TempoClock previous(old),now(out);
    for(size_t i=0;i<out.tracks.size();i++){
        auto&t=out.tracks[i];auto notes=t.notes();for(auto&e:t.events)if(!(e.status==0xff&&(e.type==0x51||e.type==0x58||e.type==0x59||e.type==3)))e.tick=std::clamp<Tick>(llround(now.beat(previous.seconds((double)e.tick/old.ppq))*out.ppq),0,0xfffffff);
        for(auto&n:notes)if(t.events[n.off].tick<=t.events[n.on].tick){t.events[n.on].tick=std::min<Tick>(0xffffffe,t.events[n.on].tick);t.events[n.off].tick=t.events[n.on].tick+1;}
        edit::sortEvents(t);
    }return out;
}
}
