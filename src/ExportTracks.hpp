#pragma once
#include "Midi.hpp"
namespace ciapo::exporting {
inline std::vector<size_t> orderedSelection(const std::vector<size_t>&order,const std::set<size_t>&selection){
    std::vector<size_t> result;for(size_t i:order)if(selection.count(i))result.push_back(i);return result;
}
inline Midi midiTracks(const Midi&m,const std::vector<size_t>&ids,const std::set<size_t>&audio){
    Midi out;out.format=1;out.ppq=m.ppq;Track conductor;
    for(const auto&t:m.tracks)for(const auto&e:t.events)if(conductorEvent(e))conductor.events.push_back(e);
    if(conductor.events.empty())conductor.events.push_back({0,0xff,0x51,{7,161,32}});
    out.tracks.push_back(conductor);
    std::set<size_t> seen;for(size_t i:ids)if(i<m.tracks.size()&&!audio.count(i)&&seen.insert(i).second&&m.tracks[i].musical()){
        Track t=m.tracks[i];t.muted=false;t.events.erase(std::remove_if(t.events.begin(),t.events.end(),conductorEvent),t.events.end());out.tracks.push_back(std::move(t));
    }return out;
}
inline bool renderTrack(size_t i,bool muted,bool solo,bool anySolo,const std::set<size_t>&ids,bool useMixer){
    return (ids.empty()||ids.count(i))&&(!useMixer||(!muted&&(!anySolo||solo)));
}
}
