#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <map>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace ciapo {
using Bytes = std::vector<uint8_t>;
using Tick = int64_t;
struct Event {
    Tick tick=0; uint8_t status=0, type=0; Bytes bytes;
    bool channel() const { return status>=0x80 && status<0xf0; }
    bool on() const { return (status&0xf0)==0x90 && bytes.size()==2 && bytes[1]>0; }
    bool off() const { return ((status&0xf0)==0x80 && bytes.size()==2) || ((status&0xf0)==0x90 && bytes.size()==2 && bytes[1]==0); }
};
struct Note { size_t on, off; Tick start, end; int pitch, velocity, channel; };
struct Track {
    std::vector<Event> events;
    int route=-1; bool muted=false;
    std::string name() const { for(auto &e:events) if(e.status==0xff && e.type==3 && !e.bytes.empty()) return std::string(e.bytes.begin(),e.bytes.end()); return {}; }
    std::vector<Note> notes() const {
        std::array<std::deque<size_t>,2048> pending;
        std::vector<Note> n;
        for(size_t i=0;i<events.size();++i) {
            auto &e=events[i]; if(!e.on()&&!e.off()) continue;
            const int key=(e.status&15)*128+e.bytes[0];
            if(e.on()) pending[key].push_back(i);
            else if(!pending[key].empty()) {
                auto k=pending[key].front(); pending[key].pop_front(); auto &s=events[k];
                if(e.tick>s.tick) n.push_back({k,i,s.tick,e.tick,s.bytes[0],s.bytes[1],s.status&15});
            }
        }
        std::stable_sort(n.begin(),n.end(),[](auto&a,auto&b){return a.start<b.start;}); return n;
    }
    bool musical() const { for(auto &e:events) if(e.channel()) return true; return false; }
    std::set<int> channels() const { std::set<int> c; for(auto&e:events) if(e.channel()) c.insert((e.status&15)+1); return c; }
};
struct Midi {
    int format=1, ppq=480; std::vector<Track> tracks;
    Tick end() const { Tick t=0; for(auto &tr:tracks) for(auto&e:tr.events) t=std::max(t,e.tick); return t; }
    std::vector<std::pair<Tick,int>> tempos() const {
        std::map<Tick,int> ts{{0,500000}};
        for(auto&tr:tracks) for(auto&e:tr.events) if(e.status==0xff&&e.type==0x51&&e.bytes.size()==3) {
            int v=(e.bytes[0]<<16)|(e.bytes[1]<<8)|e.bytes[2]; if(v>0) ts[e.tick]=v;
        }
        return {ts.begin(),ts.end()};
    }
    int tempoAt(Tick tick) const {
        int t=500000; for(auto &p:tempos()) {if(p.first>tick) break;t=p.second;}return t;
    }
};
class Reader {
public:
    const Bytes &b; size_t p=0, limit;
    Reader(const Bytes &v):b(v),limit(v.size()){}
    uint8_t get(){if(p>=limit)throw std::runtime_error("MIDI troncato");return b[p++];}
    uint32_t be(int count){uint32_t n=0;while(count--)n=(n<<8)|get();return n;}
    uint32_t vlq(){uint32_t n=0;for(int i=0;i<4;i++){auto x=get();n=(n<<7)|(x&127);if(!(x&128))return n;}throw std::runtime_error("Delta MIDI non valido");}
    Bytes take(size_t n){if(n>limit-p)throw std::runtime_error("Evento MIDI troncato");Bytes a(b.begin()+p,b.begin()+p+n);p+=n;return a;}
};
inline Midi read(const Bytes &b) {
    Reader r(b); Midi m;
    if(r.be(4)!=0x4d546864)throw std::runtime_error("Non e' un file MIDI standard");
    auto h=r.be(4); if(h<6 || h>r.limit-r.p)throw std::runtime_error("Header MIDI non valido");
    m.format=r.be(2); auto n=r.be(2); auto division=r.be(2);
    if(m.format>1||n==0||n>1024||(m.format==0&&n!=1))throw std::runtime_error("Sono supportati solo MIDI SMF tipo 0 e 1");
    if((division&0x8000)||!division)throw std::runtime_error("Timing SMPTE non supportato");
    m.ppq=division;r.p+=h-6;
    for(unsigned i=0;i<n;++i){
        if(r.be(4)!=0x4d54726b)throw std::runtime_error("Traccia MIDI mancante");
        size_t len=r.be(4), old=r.limit;
        if(len>old-r.p)throw std::runtime_error("Traccia troncata");
        r.limit=r.p+len;Track tr;Tick tick=0;uint8_t running=0;
        while(r.p<r.limit){
            tick+=r.vlq();auto s=r.get();Event e;e.tick=tick;bool run=s<128;
            if(run){if(!running)throw std::runtime_error("Running status non valido");e.status=running;e.bytes.push_back(s);}
            else e.status=s;
            if(e.channel()){
                running=e.status;int c=((e.status&0xf0)==0xc0||(e.status&0xf0)==0xd0)?1:2;
                while((int)e.bytes.size()<c){auto x=r.get();if(x>=128)throw std::runtime_error("Dati MIDI non validi");e.bytes.push_back(x);}
            }else if(e.status==0xff){running=0;e.type=r.get();e.bytes=r.take(r.vlq());}
            else if(e.status==0xf0||e.status==0xf7){running=0;e.bytes=r.take(r.vlq());}
            else throw std::runtime_error("Messaggio MIDI non supportato");
            tr.events.push_back(std::move(e));
        }
        r.limit=old;m.tracks.push_back(std::move(tr));
    }
    return m;
}
inline void be(Bytes &b,uint32_t v,int n){for(int i=n-1;i>=0;--i)b.push_back((v>>(8*i))&255);}
inline void vlq(Bytes &b,Tick v){if(v<0||v>0xfffffff)throw std::runtime_error("Delta MIDI fuori gamma");uint32_t n=v;uint8_t s[4];int i=0;s[i++]=n&127;while((n>>=7))s[i++]=(n&127)|128;while(i)b.push_back(s[--i]);}
inline Bytes write(const Midi &m,bool forPlayback=false){
    Bytes b;be(b,0x4d546864,4);be(b,6,4);be(b,m.format,2);be(b,(uint32_t)m.tracks.size(),2);be(b,m.ppq,2);
    for(const auto& tr:m.tracks){
        Bytes t;auto ev=tr.events;
        std::stable_sort(ev.begin(),ev.end(),[](auto&a,auto&b){return a.tick<b.tick;});
        Tick last=0,end=0;
        for(auto&e:ev){
            end=std::max(end,e.tick);
            if(e.status==0xff&&e.type==0x2f)continue;
            if(forPlayback&&tr.muted&&(e.channel()||e.status==0xf0||e.status==0xf7))continue;
            vlq(t,e.tick-last);last=e.tick;auto s=e.status;
            if(e.channel()&&tr.route>=0)s=(s&0xf0)|(tr.route&15);
            t.push_back(s);
            if(s==0xff){t.push_back(e.type);vlq(t,e.bytes.size());}
            else if(s==0xf0||s==0xf7)vlq(t,e.bytes.size());
            t.insert(t.end(),e.bytes.begin(),e.bytes.end());
        }
        vlq(t,end-last);t.insert(t.end(),{0xff,0x2f,0});be(b,0x4d54726b,4);be(b,(uint32_t)t.size(),4);b.insert(b.end(),t.begin(),t.end());
    }return b;
}
// Keep a single conductor track and a stable one-to-one mapping between
// each musical MIDI track and its own AVAudioUnit destination.
inline bool conductorEvent(const Event&e){return e.status==0xff&&(e.type==0x51||e.type==0x58||e.type==0x59);}
inline Midi sequencerMidi(const Midi&m, int selected=-1){
    Midi out;out.format=1;out.ppq=m.ppq;Track conductor;
    for(const auto&tr:m.tracks)for(const auto&e:tr.events)if(conductorEvent(e))conductor.events.push_back(e);
    if(conductor.events.empty())conductor.events.push_back({0,0xff,0x51,{7,161,32}});
    out.tracks.push_back(conductor);
    for(size_t i=0;i<m.tracks.size();i++){
        if((selected>=0&&(int)i!=selected)||!m.tracks[i].musical())continue;
        Track t=m.tracks[i];t.muted=false;
        t.events.erase(std::remove_if(t.events.begin(),t.events.end(),conductorEvent),t.events.end());
        out.tracks.push_back(std::move(t));
    }
    return out;
}
inline size_t appendMidi(Midi&dst,const Midi&src,const std::string&fallback){
    size_t added=0;
    for(auto &source:src.tracks){
        if(!source.musical())continue;
        Track t=source;auto notes=t.notes();
        for(auto&e:t.events)e.tick=std::llround((long double)e.tick*dst.ppq/src.ppq);
        for(auto&n:notes)if(t.events[n.off].tick<=t.events[n.on].tick)t.events[n.off].tick=t.events[n.on].tick+1;
        t.events.erase(std::remove_if(t.events.begin(),t.events.end(),conductorEvent),t.events.end());
        if(t.name().empty()){auto name=fallback+(added?" "+std::to_string(added+1):"");t.events.insert(t.events.begin(),Event{0,0xff,3,Bytes(name.begin(),name.end())});}
        std::stable_sort(t.events.begin(),t.events.end(),[](auto&a,auto&b){return a.tick<b.tick;});
        dst.tracks.push_back(std::move(t));++added;
    }
    if(added)dst.format=1;
    return added;
}
struct Humanize {double timingMs=10, velocity=5, lengthPct=4; int protectBelow=36; unsigned seed=42;};
inline Midi humanize(const Midi &src,Humanize opt){
    Midi out=src;std::mt19937 rng(opt.seed);std::uniform_real_distribution<double> dist(-1,1);auto rnd=[&](){return dist(rng);};
    auto tempos=src.tempos();
    for(auto &tr:out.tracks){
        auto notes=tr.notes();if(notes.empty())continue;
        std::map<int,std::vector<size_t>> byPitch;
        for(size_t i=0;i<notes.size();i++)byPitch[notes[i].channel*128+notes[i].pitch].push_back(i);
        // Keep simultaneous chord starts coherent; vary note-to-note touch only slightly.
        std::vector<Tick> start(notes.size()),end(notes.size());
        std::array<std::vector<Tick>,16> anchors;
        for(auto&e:tr.events) if(e.channel() && (((e.status&0xf0)==0xb0&&(e.bytes[0]==64||e.bytes[0]==66||e.bytes[0]==67))||(e.status&0xf0)==0xc0||
            (e.on()&&e.bytes[0]<opt.protectBelow))) anchors[e.status&15].push_back(e.tick);
        Tick chordTick=-1000000; double chordShift=0;size_t tempoIndex=0;
        for(size_t i=0;i<notes.size();i++){
            auto &n=notes[i]; start[i]=n.start;end[i]=n.end;
            while(tempoIndex+1<tempos.size()&&tempos[tempoIndex+1].first<=n.start)++tempoIndex;
            double ticksPerMs=1000.0*src.ppq/tempos[tempoIndex].second;
            if(n.start-chordTick>std::max<Tick>(1,std::llround(5*ticksPerMs))){chordTick=n.start;chordShift=rnd();}
            if(n.pitch<opt.protectBelow || n.end-n.start<std::max<Tick>(2,src.ppq/64))continue;
            start[i]=std::max<Tick>(0,n.start+std::llround(opt.timingMs*ticksPerMs*(.87*chordShift+.13*rnd())));
            auto &a=anchors[n.channel];auto next=std::upper_bound(a.begin(),a.end(),n.start);
            if(next!=a.begin())start[i]=std::max(start[i],*std::prev(next));
            if(next!=a.end())start[i]=std::min(start[i],*next-1);
            auto dur=n.end-n.start;
            end[i]=start[i]+std::max<Tick>(1,std::llround(dur*(1.0+opt.lengthPct*.01*rnd())));
            int v=std::clamp((int)std::llround(n.velocity+opt.velocity*rnd()),1,127);
            tr.events[n.on].bytes[1]=uint8_t(v);
        }
        // Preserve deliberately overlapping repeated pitches unchanged; prevent newly created overlaps.
        for(auto &[key,indices]:byPitch){
            bool overlaps=false;for(size_t j=1;j<indices.size();j++)if(notes[indices[j-1]].end>notes[indices[j]].start)overlaps=true;
            if(overlaps){for(auto i:indices){start[i]=notes[i].start;end[i]=notes[i].end;}}
            else for(size_t j=0;j<indices.size();j++){
                auto i=indices[j]; auto &n=notes[i];
                Tick lo=j?notes[indices[j-1]].end:0;
                Tick hi=j+1<indices.size()?notes[indices[j+1]].start-1:std::max(n.end,start[i])+std::max<Tick>(1,src.ppq);
                if(hi<lo){start[i]=n.start;end[i]=n.end;continue;}
                start[i]=std::clamp(start[i],lo,hi);end[i]=std::max(start[i]+1,end[i]);
                if(j+1<indices.size())end[i]=std::min(end[i],std::max(start[i]+1,notes[indices[j+1]].start));
            }
            if(!overlaps)for(size_t j=1;j<indices.size();j++){
                auto a=indices[j-1],z=indices[j];if(end[a]>start[z]){end[a]=start[z];if(end[a]<=start[a]){start[a]=notes[a].start;end[a]=notes[a].end;start[z]=notes[z].start;end[z]=notes[z].end;}}
            }
        }
        for(size_t i=0;i<notes.size();i++){tr.events[notes[i].on].tick=start[i];tr.events[notes[i].off].tick=end[i];}
        std::stable_sort(tr.events.begin(),tr.events.end(),[](auto&a,auto&b){return a.tick<b.tick;});
    }
    return out;
}
}
