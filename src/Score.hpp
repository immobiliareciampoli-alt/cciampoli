#pragma once
#include "Midi.hpp"
#include <sstream>
#include <limits>
#include <numeric>
#include <tuple>
#include <cctype>
namespace ciapo::score {
constexpr int DIV=8;
using Unit=int64_t;
struct Meter {int num=4,den=4;bool operator==(const Meter&o)const{return num==o.num&&den==o.den;}};
struct Key {int fifths=0,minor=0;bool operator==(const Key&o)const{return fifths==o.fifths&&minor==o.minor;}};
struct Measure {Unit start=0,len=32;Meter meter;Key key;int tempo=500000;};
struct Pitch {char step='C';int alter=0,octave=4;int diatonic()const{static const std::string letters="CDEFGAB";return octave*7+(int)letters.find(step);}};
struct Symbol {Unit at=0;int len=8,base=8,staff=0,voice=0;bool dot=false,rest=false,measureRest=false,tieIn=false,tieOut=false;std::vector<int> pitches;};
struct Part {std::string name;int staves=1;bool bass=false;std::vector<Measure> measures;std::vector<std::vector<Symbol>> symbols;};
struct ChartBar {Measure measure;std::vector<std::pair<Unit,std::string>> chords;};
inline Unit unit(Tick t,int ppq){return std::llround((long double)t*DIV/ppq);}
inline Unit snapped(Tick t,int ppq,int snap){return std::llround((long double)t*DIV/ppq/snap)*snap;}
inline bool percussion(const Track&t){auto cc=t.channels();if(cc.size()==1&&*cc.begin()==10)return true;std::string n=t.name();for(char&c:n)c=std::tolower((unsigned char)c);return n.find("drum")!=std::string::npos||n.find("batter")!=std::string::npos||n.find("percuss")!=std::string::npos;}
inline std::vector<Measure> measures(const Midi&m,Unit required=0){
    std::map<Unit,Meter> meters{{0,{4,4}}};std::map<Unit,Key> keys{{0,{0,0}}};
    for(auto&t:m.tracks)for(auto&e:t.events)if(e.status==0xff){
        if(e.type==0x58&&e.bytes.size()>=2&&e.bytes[0]>0&&e.bytes[0]<=32&&e.bytes[1]<=5)meters[unit(e.tick,m.ppq)]={(int)e.bytes[0],1<<e.bytes[1]};
        if(e.type==0x59&&e.bytes.size()>=2){int k=(int)(int8_t)e.bytes[0];if(k>=-7&&k<=7)keys[unit(e.tick,m.ppq)]={k,e.bytes[1]?1:0};}
    }
    Unit end=std::max({Unit(1),unit(m.end(),m.ppq),required});std::vector<Measure> out;Unit start=0;auto tempo=m.tempos();size_t ti=0;
    for(int count=0;start<end&&count<4096;count++){auto meter=std::prev(meters.upper_bound(start))->second;auto key=std::prev(keys.upper_bound(start))->second;
        Unit len=std::max<Unit>(1,meter.num*DIV*4/meter.den);auto next=meters.upper_bound(start);if(next!=meters.end()&&next->first<start+len)len=next->first-start;
        while(ti+1<tempo.size()&&unit(tempo[ti+1].first,m.ppq)<=start)++ti;
        out.push_back({start,len,meter,key,tempo[ti].second});start+=len;
    }
    if(start<end)throw std::runtime_error("Partitura troppo lunga (max 4096 battute)");
    return out;
}
inline Pitch spelling(int midi,int fifths){
    static const char* sharp="CCDDEFFGGAAB";static const int sa[]={0,1,0,1,0,0,1,0,1,0,1,0};
    static const char fstep[]={'C','D','D','E','E','F','G','G','A','A','B','B'};static const int fa[]={0,-1,0,-1,0,0,-1,0,-1,0,-1,0};
    int pc=midi%12;return {fifths<0?fstep[pc]:sharp[pc],fifths<0?fa[pc]:sa[pc],midi/12-1};
}
inline int keyAlter(char step,int fifths){std::string letters=fifths>=0?"FCGDAEB":"BEADGCF";auto p=letters.find(step);return p<(size_t)std::abs(fifths)?(fifths>=0?1:-1):0;}
inline int staffMode(const Track&t,int mode){if(mode!=0)return mode;auto n=t.notes();if(n.empty())return 2;std::string label=t.name();for(char&c:label)c=std::tolower((unsigned char)c);if(label.find("piano")!=std::string::npos||label.find("keys")!=std::string::npos)return 1;int lows=0,highs=0,sum=0;for(auto&x:n){lows+=x.pitch<60;highs+=x.pitch>=60;sum+=x.pitch;}if(lows>n.size()/5&&highs>n.size()/5&&!percussion(t))return 1;return double(sum)/n.size()<60?3:2;}
struct Group {Unit begin,end;int staff,voice;std::vector<int> pitches;};
inline std::pair<int,bool> noteShape(int n){switch(n){case 48:return{32,true};case 32:return{32,false};case 24:return{16,true};case 16:return{16,false};case 12:return{8,true};case 8:return{8,false};case 6:return{4,true};case 4:return{4,false};case 3:return{2,true};case 2:return{2,false};default:return{1,false};}}
inline int durationPiece(Unit left){for(int n:{48,32,24,16,12,8,6,4,3,2,1})if(n<=left)return n;return 1;}
inline const char* noteType(int base){switch(base){case 32:return"whole";case 16:return"half";case 8:return"quarter";case 4:return"eighth";case 2:return"16th";default:return"32nd";}}
inline Part makePart(const Midi&m,size_t idx,int mode=0,int snap=2,const std::string&fallback="Parte",bool readable=false){
    if(idx>=m.tracks.size())throw std::runtime_error("Traccia non valida");const Track&t=m.tracks[idx];snap=std::clamp(snap,1,4);mode=staffMode(t,mode);
    Part p;p.name=t.name().empty()?fallback:t.name();p.staves=mode==1?2:1;p.bass=mode==3;
    std::map<std::tuple<Unit,Unit,int>,std::vector<int>> grouped;Unit end=0;
    struct Q{Unit a,b;int staff,pitch;};std::vector<Q> q;std::array<std::set<Unit>,2> starts;
    for(auto&n:t.notes()){Unit a=std::max<Unit>(0,snapped(n.start,m.ppq,snap)),b=std::max(a+snap,snapped(n.end,m.ppq,snap));int staff=p.staves==2&&n.pitch<60?1:0;if(readable){Unit len=b-a;int best=(int)len;Unit distance=snap+1;for(int d:{1,2,3,4,6,8,12,16,24,32,48})if(d>=snap&&std::abs((Unit)d-len)<distance){distance=std::abs((Unit)d-len);best=d;}if(best!=len&&std::abs((Unit)best-len)<=snap)b=a+best;}q.push_back({a,b,staff,n.pitch});starts[staff].insert(a);}
    if(readable){
        // Quantize articulation only on paper: slight overlaps from a live MIDI
        // performance should not create a new staff voice or a cascade of ties.
        std::map<std::pair<Unit,int>,std::vector<size_t>> chordGroups;for(size_t i=0;i<q.size();i++)chordGroups[{q[i].a,q[i].staff}].push_back(i);
        for(auto&[key,indices]:chordGroups){std::vector<Unit> ends;for(size_t i:indices)ends.push_back(q[i].b);std::sort(ends.begin(),ends.end());Unit median=ends[ends.size()/2];
            for(size_t i:indices){auto&n=q[i];if(std::abs(n.b-median)<=snap)n.b=median;auto next=starts[n.staff].upper_bound(n.a);if(next!=starts[n.staff].end()&&n.b>*next&&n.b-*next<=snap)n.b=*next;n.b=std::max(n.a+snap,n.b);}
        }
    }
    for(auto&n:q){grouped[{n.a,n.b,n.staff}].push_back(n.pitch);end=std::max(end,n.b);}
    std::array<std::vector<Unit>,2> ends;std::vector<Group> groups;
    for(auto&[k,v]:grouped){auto[a,b,staff]=k;auto &ve=ends[staff];size_t voice=0;while(voice<ve.size()&&ve[voice]>a)voice++;if(voice==ve.size())ve.push_back(b);else ve[voice]=b;
        std::sort(v.begin(),v.end());v.erase(std::unique(v.begin(),v.end()),v.end());groups.push_back({a,b,staff,(int)voice,v});}
    p.measures=measures(m,end);p.symbols.resize(p.measures.size());
    std::array<std::map<int,std::vector<const Group*>>,2> byVoice;
    for(auto&g:groups)byVoice[g.staff][g.voice].push_back(&g);
    for(size_t mi=0;mi<p.measures.size();mi++){auto &bar=p.measures[mi];Unit stop=bar.start+bar.len;auto &out=p.symbols[mi];
        for(int staff=0;staff<p.staves;staff++){size_t vc=std::max<size_t>(1,ends[staff].size());for(size_t voice=0;voice<vc;voice++){auto &lane=byVoice[staff][voice];
            auto addRests=[&](Unit from,Unit to){if(to<=from)return;if(from==bar.start&&to==stop){out.push_back({0,(int)bar.len,32,staff,(int)voice,false,true,true,false,false,{}});return;}while(from<to){int d=durationPiece(to-from);auto[base,dot]=noteShape(d);out.push_back({from-bar.start,d,base,staff,(int)voice,dot,true,false,false,false,{}});from+=d;}};
            Unit cursor=bar.start;
            for(auto*g:lane){if(g->end<=bar.start)continue;if(g->begin>=stop)break;Unit from=std::max(g->begin,bar.start),to=std::min(g->end,stop);if(from>cursor)addRests(cursor,from);
                while(from<to){int d=durationPiece(to-from);auto[base,dot]=noteShape(d);out.push_back({from-bar.start,d,base,staff,(int)voice,dot,false,false,from>g->begin,from+d<g->end,g->pitches});from+=d;}cursor=std::max(cursor,to);}
            addRests(cursor,stop);
        }}
        std::stable_sort(out.begin(),out.end(),[](auto&a,auto&b){return std::tie(a.staff,a.voice,a.at)<std::tie(b.staff,b.voice,b.at);});
    }
    return p;
}
inline std::string esc(const std::string&s){std::string out;for(unsigned char c:s){switch(c){case '&':out+="&amp;";break;case '<':out+="&lt;";break;case '>':out+="&gt;";break;case '"':out+="&quot;";break;case '\'':out+="&apos;";break;default:if(c>=32||c==9||c==10)out+=(char)c;}}return out;}
inline std::string musicXML(const std::vector<Part>&parts,const std::string&title){
    std::ostringstream s;s<<"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<score-partwise version=\"4.0\">\n<work><work-title>"<<esc(title)<<"</work-title></work>\n<part-list>\n";
    for(size_t pi=0;pi<parts.size();pi++)s<<"<score-part id=\"P"<<pi+1<<"\"><part-name>"<<esc(parts[pi].name)<<"</part-name></score-part>\n";s<<"</part-list>\n";
    for(size_t pi=0;pi<parts.size();pi++){auto&p=parts[pi];s<<"<part id=\"P"<<pi+1<<"\">\n";for(size_t mi=0;mi<p.measures.size();mi++){auto&b=p.measures[mi];s<<"<measure number=\""<<mi+1<<"\">\n";
        bool change=mi==0||!(b.meter==p.measures[mi-1].meter)||!(b.key==p.measures[mi-1].key);if(change){s<<"<attributes><divisions>"<<DIV<<"</divisions><key><fifths>"<<b.key.fifths<<"</fifths><mode>"<<(b.key.minor?"minor":"major")<<"</mode></key><time><beats>"<<b.meter.num<<"</beats><beat-type>"<<b.meter.den<<"</beat-type></time>";if(p.staves==2)s<<"<staves>2</staves>";for(int st=0;st<p.staves;st++){bool bass=(p.bass||st==1);s<<"<clef"<<(p.staves==2?" number=\""+std::to_string(st+1)+"\"":"")<<"><sign>"<<(bass?"F":"G")<<"</sign><line>"<<(bass?4:2)<<"</line></clef>";}s<<"</attributes>\n";}
        if(mi==0||b.tempo!=p.measures[mi-1].tempo)s<<"<direction placement=\"above\"><direction-type><metronome><beat-unit>quarter</beat-unit><per-minute>"<<std::round(60000000./b.tempo)<<"</per-minute></metronome></direction-type><sound tempo=\""<<60000000./b.tempo<<"\"/></direction>\n";
        int oldStaff=-1,oldVoice=-1;for(auto&x:p.symbols[mi]){if(oldStaff>=0&&(x.staff!=oldStaff||x.voice!=oldVoice))s<<"<backup><duration>"<<b.len<<"</duration></backup>\n";oldStaff=x.staff;oldVoice=x.voice;
            size_t count=x.rest?1:x.pitches.size();for(size_t ni=0;ni<count;ni++){s<<"<note>";if(ni)s<<"<chord/>";if(x.rest)s<<(x.measureRest?"<rest measure=\"yes\"/>":"<rest/>");else{auto n=spelling(x.pitches[ni],b.key.fifths);s<<"<pitch><step>"<<n.step<<"</step>";if(n.alter)s<<"<alter>"<<n.alter<<"</alter>";s<<"<octave>"<<n.octave<<"</octave></pitch>";}
                s<<"<duration>"<<x.len<<"</duration>";if(x.tieIn&&!x.rest)s<<"<tie type=\"stop\"/>";if(x.tieOut&&!x.rest)s<<"<tie type=\"start\"/>";s<<"<voice>"<<x.staff*100+x.voice+1<<"</voice>";if(!x.measureRest){s<<"<type>"<<noteType(x.base)<<"</type>";if(x.dot)s<<"<dot/>";}if(p.staves==2)s<<"<staff>"<<x.staff+1<<"</staff>";if(!x.rest&&(x.tieIn||x.tieOut)){s<<"<notations>";if(x.tieIn)s<<"<tied type=\"stop\"/>";if(x.tieOut)s<<"<tied type=\"start\"/>";s<<"</notations>";}s<<"</note>\n";}
        }s<<"</measure>\n";}s<<"</part>\n";}s<<"</score-partwise>\n";return s.str();
}
inline std::string chordName(const std::array<double,12>&w,int bass){
    double total=std::accumulate(w.begin(),w.end(),0.);if(total<.1)return "—";std::array<double,12> n=w;for(auto&x:n)x/=total;
    static const char*names[]={"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"};
    struct T{const char*s;std::vector<int> tones;std::vector<int> must;};
    const std::vector<T> ts={{"",{0,4,7},{0,4}},{"m",{0,3,7},{0,3}},{"7",{0,4,7,10},{0,4,10}},{"maj7",{0,4,7,11},{0,4,11}},{"m7",{0,3,7,10},{0,3,10}},{"sus2",{0,2,7},{0,2}},{"sus4",{0,5,7},{0,5}},{"dim",{0,3,6},{0,3,6}},{"aug",{0,4,8},{0,4,8}},{"m7b5",{0,3,6,10},{0,3,6,10}},{"add9",{0,2,4,7},{0,2,4}},{"m(add9)",{0,2,3,7},{0,2,3}},{"9",{0,2,4,7,10},{0,2,4,10}},{"m9",{0,2,3,7,10},{0,2,3,10}},{"maj9",{0,2,4,7,11},{0,2,4,11}},{"6",{0,4,7,9},{0,4,9}},{"m6",{0,3,7,9},{0,3,9}}};
    double best=-1e9;int root=-1;const T*hit=nullptr;for(int r=0;r<12;r++)for(auto&t:ts){double included=0,missing=0;for(int pc:t.tones)included+=n[(r+pc)%12];for(int pc:t.must)if(n[(r+pc)%12]<.035)missing+=.33;double score=1.8*included-missing-.045*(t.tones.size()-3)+.2*n[r]+(bass==r?.16:0.);if(score>best){best=score;root=r;hit=&t;}}
    int strong=0;for(auto x:n)if(x>.06)strong++;if(!hit||strong<2||best<.55)return "—";std::string result=std::string(names[root])+hit->s;
    if(bass>=0&&bass!=root&&std::find(hit->tones.begin(),hit->tones.end(),(bass-root+12)%12)!=hit->tones.end()&&n[bass]>.08)result+="/"+std::string(names[bass]);return result;
}
inline std::vector<ChartBar> chordChart(const Midi&m,int perBar=2){
    perBar=std::clamp(perBar,1,4);auto bars=measures(m);std::vector<Note> notes;for(auto&t:m.tracks)if(t.musical()&&!percussion(t)){auto n=t.notes();for(auto&x:n)if(x.channel!=9)notes.push_back(x);}
    std::vector<ChartBar> chart;for(auto&b:bars){ChartBar row;row.measure=b;std::string last;
        for(int j=0;j<perBar;j++){Unit a=b.start+b.len*j/perBar,z=b.start+b.len*(j+1)/perBar;if(z<=a)continue;double start=(double)a*m.ppq/DIV,end=(double)z*m.ppq/DIV;std::array<double,12>w{};int bass=-1;int lowest=128;
            for(auto&n:notes){double d=std::min((double)n.end,end)-std::max((double)n.start,start);if(d<=0)continue;w[n.pitch%12]+=d*(.8+.2*n.velocity/127.);if(d>(end-start)*.35&&n.pitch<lowest){lowest=n.pitch;bass=n.pitch%12;}}
            std::string chord=chordName(w,bass);if(j==0||chord!=last)row.chords.push_back({a-b.start,chord});last=chord;
        }chart.push_back(std::move(row));}return chart;
}
}
