#include "../src/Score.hpp"
#include "../src/Engraving.hpp"
#include <cassert>
#include <iostream>
#include <fstream>
using namespace ciapo;
using namespace ciapo::score;
int main(int argc,char**argv){
    Midi m;m.ppq=480;m.tracks.resize(3);
    m.tracks[0].events={{0,0xff,0x58,{3,2,24,8}},{1440,0xff,0x58,{6,3,24,8}},{0,0xff,0x59,{255,0}},{0,0xff,0x51,{7,161,32}}};
    m.tracks[1].events={{0,0xff,3,{'P','i','a','n','o'}},{0,0x90,0,{48,80}},{0,0x90,0,{60,80}},{0,0x90,0,{64,80}},{0,0x90,0,{67,80}},{1440,0x80,0,{48,0}},{1680,0x80,0,{60,0}},{1680,0x80,0,{64,0}},{1680,0x80,0,{67,0}},{1680,0x90,0,{57,80}},{1680,0x90,0,{69,70}},{2400,0x80,0,{57,0}},{2400,0x80,0,{69,0}}};
    m.tracks[2].events={{0,0x99,0,{36,120}},{480,0x89,0,{36,0}}};
    auto p=makePart(m,1,1,2);assert(p.staves==2&&p.measures.size()==2);assert(p.measures[0].meter.num==3&&p.measures[1].meter.den==8);
    bool tie=false;for(size_t i=0;i<p.measures.size();i++){std::map<std::pair<int,int>,int> counts;for(auto&s:p.symbols[i]){counts[{s.staff,s.voice}]+=s.len;tie|=s.tieOut;}for(auto&[k,c]:counts)assert(c==p.measures[i].len);}assert(tie);
    auto xml=musicXML({p},"A & B");assert(xml.find("A &amp; B")!=std::string::npos&&xml.find("<staves>2</staves>")!=std::string::npos&&xml.find("<tie type=\"start\"/>")!=std::string::npos);
    auto c=chordChart(m,1);assert(c.size()==2&&c[0].chords[0].second=="C");
    std::array<double,12> w{};for(int pc:{7,10,2,5,9})w[pc]=1;assert(chordName(w,7)=="Gm9");assert(spelling(61,-1).step=='D'&&spelling(61,-1).alter==-1);
    auto clean=makePart(m,1,1,2,"Parte",true);assert(clean.staves==2);auto layout=ciapo::engrave::layout(clean,0,clean.measures.size());assert(layout.size()==2&&layout[0].position(0)<layout[0].position(clean.measures[0].len));assert(layout[0].x+layout[0].w<=layout[1].x+.001);
    if(argc>1){std::ofstream f(argv[1]);f<<xml;}
    std::cout<<"Score: grand staff, meter change, complete voices, ties, MusicXML and chord detection passed.\n";
}
