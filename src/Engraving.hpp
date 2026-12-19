#pragma once
#include "Score.hpp"
namespace ciapo::engrave {
using namespace score;
struct BarLayout {
    size_t index;double x,w,pad;
    std::map<Unit,double> positions;
    double position(Unit at)const{
        auto it=positions.find(at);if(it!=positions.end())return it->second;
        auto next=positions.lower_bound(at);if(next==positions.begin())return next==positions.end()?x+pad:next->second;if(next==positions.end())return std::prev(next)->second;
        auto p=std::prev(next);double frac=(double)(at-p->first)/(next->first-p->first);return p->second+(next->second-p->second)*frac;
    }
};
inline size_t density(const Part&p,size_t i){std::set<Unit>o;for(auto&s:p.symbols[i])if(!s.rest||s.voice==0)o.insert(s.at);return o.size();}
inline int barsPerSystem(const Part&p){size_t max=0;for(size_t i=0;i<p.measures.size();i++)max=std::max(max,density(p,i));return p.staves==2?(max>21?1:2):(max>25?1:max>15?2:3);}
inline int systemsPerPage(const Part&p){return p.staves==2?2:3;}
inline double rowHeight(const Part&p){return p.staves==2?215:143;}
inline double staffGap(const Part&p){return p.staves==2?83:0;}
inline double systemTop(const Part&p,int row){return 111+row*rowHeight(p);}
inline std::vector<BarLayout> layout(const Part&p,size_t begin,size_t end,double left=75,double right=807){
    std::vector<double>weights;double sum=0;for(size_t i=begin;i<end;i++){double weight=1.+.085*density(p,i);weights.push_back(weight);sum+=weight;}
    std::vector<BarLayout>out;double x=left;for(size_t i=begin;i<end;i++){auto&b=p.measures[i];double bw=(right-left)*weights[i-begin]/sum;bool key=i==begin||!(b.key==p.measures[i-1].key),meter=i==begin||!(b.meter==p.measures[i-1].meter);
        double pad=14+(key?std::abs(b.key.fifths)*10+4:0)+(meter?23:0);BarLayout bar{i,x,bw,pad,{}};std::set<Unit>onsets{0,b.len};for(auto&s:p.symbols[i])if(!s.rest||s.voice==0)onsets.insert(s.at);
        // Equal minimum visual spacing, blended with rhythmic distance.
        std::vector<Unit>v(onsets.begin(),onsets.end());double usable=std::max(1.,bw-pad-20);double total=0;std::vector<double>steps;for(size_t k=1;k<v.size();k++){double step=1.+.7*std::sqrt(std::max(0.,double(v[k]-v[k-1])));steps.push_back(step);total+=step;}double at=x+pad+5;for(size_t k=0;k<v.size();k++){bar.positions[v[k]]=at;if(k<steps.size())at+=usable*steps[k]/total;}
        out.push_back(bar);x+=bw;
    }return out;
}
struct Beam {std::vector<const Symbol*> notes;bool up;double y;};
inline int flags(const Symbol&s){return s.base==4?1:s.base==2?2:s.base==1?3:0;}
inline std::vector<Beam> beams(const Part&p,size_t i,int staff,double top){
    auto&b=p.measures[i];std::map<int,std::vector<const Symbol*>> voices;for(auto&s:p.symbols[i])if(s.staff==staff)voices[s.voice].push_back(&s);
    std::vector<Beam>out;int base=p.bass||staff==1?18:30;Unit group=b.meter.den==8&&b.meter.num%3==0?12:std::max<Unit>(1,DIV*4/b.meter.den);
    for(auto&[v,items]:voices){std::sort(items.begin(),items.end(),[](auto*a,auto*b){return a->at<b->at;});std::vector<const Symbol*>run;
        auto flush=[&](){if(run.size()>1){double avg=0,lo=1e9,hi=-1e9;size_t n=0;for(auto*s:run)for(int pitch:s->pitches){double d=spelling(pitch,b.key.fifths).diatonic()-base;avg+=d;++n;double y=top+32-4*d;lo=std::min(lo,y);hi=std::max(hi,y);}if(n){bool up=v==0?avg/n<4:v%2==0;out.push_back({run,up,up?lo-25:hi+25});}}run.clear();};
        for(auto*s:items){if(s->rest||!flags(*s)||s->pitches.empty()){flush();continue;}if(!run.empty()&&(run.back()->at+run.back()->len!=s->at||run.front()->at/group!=s->at/group))flush();run.push_back(s);}flush();
    }return out;
}
}
