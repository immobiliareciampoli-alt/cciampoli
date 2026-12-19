#include "../src/Tempo.hpp"
#include <cassert>
#include <iostream>
using namespace ciapo;
int main(){Midi m;m.tracks.resize(2);m.tracks[0].events={{0,0xff,0x51,{7,161,32}},{480,0xff,0x51,{9,39,192}}};m.tracks[1].events={{480,0x90,0,{60,90}},{960,0x80,0,{60,0}}};tempo::scale(m,100);assert(m.tempoAt(0)==600000&&m.tempoAt(480)==720000);assert(m.tracks[1].notes().front().start==480);for(double bpm:{80.,104.,120.,150.,175.}){std::vector<double>e(4000);for(int i=0;i<80;i++){int p=std::lround(i*6000/bpm);if(p+1>=int(e.size()))break;e[p]=1;e[p+1]=.4;}auto a=tempo::estimate(e,100);std::cout<<bpm<<" -> "<<a.bpm<<" ("<<a.strength<<")\n";assert(std::abs(a.bpm-bpm)<3||std::abs(a.bpm*2-bpm)<3||std::abs(a.bpm-bpm*2)<3);}assert(tempo::estimate(std::vector<double>(1000,0),100).bpm==0);std::cout<<"Tempo scale and beat detection passed.\n";}
