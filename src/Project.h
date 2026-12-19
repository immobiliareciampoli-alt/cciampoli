#pragma once
// Binary property list, never an executable archive. No API credentials.
static NSData* rawMidi(const Midi&m){Midi copy=m;for(auto&t:copy.tracks)t.route=-1;return dataFor(copy);}
static NSDictionary* unitRecord(AVAudioUnit*u){
    if(!u)return @{};
    AudioComponentDescription d=u.audioComponentDescription;
    NSMutableDictionary*r=[@{@"type":@(d.componentType),@"subtype":@(d.componentSubType),@"manufacturer":@(d.componentManufacturer),@"name":u.name?:@""} mutableCopy];
    @try{NSDictionary*s=u.AUAudioUnit.fullStateForDocument?:u.AUAudioUnit.fullState;if(s&&[NSPropertyListSerialization propertyList:s isValidForFormat:NSPropertyListBinaryFormat_v1_0])r[@"state"]=s;}@catch(NSException*e){(void)e;}
    return r;
}
static NSDictionary* stripRecord(ChannelStrip*s,const Track&t){
    NSMutableArray*fx=[NSMutableArray array];for(NSUInteger i=0;i<s.fx.count;i++)[fx addObject:@{@"unit":unitRecord(s.fx[i]),@"enabled":s.fxEnabled[i]}];
    return @{@"fx":fx,@"route":@(t.route),@"muted":@(t.muted),@"solo":@(s.solo),@"gain":@(s.gainDB),@"pan":@(s.pan),@"low":@(s.low),@"mid":@(s.mid),@"high":@(s.high),@"threshold":@(s.threshold),@"headroom":@(s.headroom),@"makeup":@(s.makeup),@"attack":@(s.attack),@"release":@(s.releaseTime),@"eq":@(s.eqOn),@"comp":@(s.compOn),@"insertOn":@(s.insertOn),@"instrument":unitRecord(s.instrument),@"insert":unitRecord(s.insert)};
}
static double projectNumber(NSDictionary*d,NSString*k,double def,double lo,double hi){id v=d[k];if(![v isKindOfClass:[NSNumber class]]||!std::isfinite([v doubleValue]))return def;return std::clamp([v doubleValue],lo,hi);}
static void applyStripRecord(ChannelStrip*s,Track&t,NSDictionary*r){
    t.route=(int)projectNumber(r,@"route",-1,-1,15);t.muted=projectNumber(r,@"muted",0,0,1);s.solo=projectNumber(r,@"solo",0,0,1);
    s.gainDB=projectNumber(r,@"gain",-3,-60,6);s.pan=projectNumber(r,@"pan",0,-1,1);s.low=projectNumber(r,@"low",0,-12,12);s.mid=projectNumber(r,@"mid",0,-12,12);s.high=projectNumber(r,@"high",0,-12,12);
    s.threshold=projectNumber(r,@"threshold",-18,-50,0);s.headroom=projectNumber(r,@"headroom",5,.1,30);s.makeup=projectNumber(r,@"makeup",0,-12,20);s.attack=projectNumber(r,@"attack",.01,.001,.15);s.releaseTime=projectNumber(r,@"release",.15,.02,1);s.eqOn=projectNumber(r,@"eq",1,0,1);s.compOn=projectNumber(r,@"comp",0,0,1);s.insertOn=projectNumber(r,@"insertOn",1,0,1);
}
static NSMutableDictionary* encodeLines(NSDictionary<NSNumber*,NSString*>*values){NSMutableDictionary*r=[NSMutableDictionary dictionary];for(NSNumber*i in values)r[i.stringValue]=values[i];return r;}
static NSMutableDictionary<NSNumber*,NSString*>* decodeLines(id v){NSMutableDictionary*r=[NSMutableDictionary dictionary];if(![v isKindOfClass:[NSDictionary class]])return r;for(id k in v){if(![k isKindOfClass:[NSString class]]||[k length]>5)continue;NSScanner*s=[NSScanner scannerWithString:k];NSInteger i;if([s scanInteger:&i]&&s.isAtEnd&&i>=0&&i<4096&&[v[k] isKindOfClass:[NSString class]])r[@(i)]=v[k];}return r;}
static NSData* encodeProject(const Midi&original,const Midi&working,NSDictionary*state,NSError**error){
    NSMutableDictionary*p=[state mutableCopy];p[@"magic"]=@"CiapoStudioProject";p[@"version"]=@4;p[@"original"]=rawMidi(original);p[@"midi"]=rawMidi(working);
    return [NSPropertyListSerialization dataWithPropertyList:p format:NSPropertyListBinaryFormat_v1_0 options:0 error:error];
}
static NSDictionary* decodeProject(NSData*d,Midi&original,Midi&working){
    if(!d.length||d.length>256*1024*1024)throw std::runtime_error("Progetto vuoto o troppo grande");
    NSError*e=nil;id obj=[NSPropertyListSerialization propertyListWithData:d options:NSPropertyListImmutable format:NULL error:&e];
    if(![obj isKindOfClass:[NSDictionary class]]||![obj[@"magic"] isEqual:@"CiapoStudioProject"]||(![obj[@"version"] isEqual:@1]&&![obj[@"version"] isEqual:@2]&&![obj[@"version"] isEqual:@3]&&![obj[@"version"] isEqual:@4]))throw std::runtime_error("Formato di progetto non supportato");
    NSData*a=obj[@"original"],*b=obj[@"midi"];
    if(![a isKindOfClass:[NSData class]]||![b isKindOfClass:[NSData class]]||!a.length||!b.length)throw std::runtime_error("MIDI mancanti nel progetto");
    auto pa=(const uint8_t*)a.bytes,pb=(const uint8_t*)b.bytes;
    Midi source=read(Bytes(pa,pa+a.length)),next=read(Bytes(pb,pb+b.length));if(source.tracks.size()!=next.tracks.size()||source.ppq!=next.ppq)throw std::runtime_error("Tracce del progetto incoerenti");
    int count=0;for(auto&t:next.tracks)if(t.musical())count++;if(!count||count>32)throw std::runtime_error("Numero di tracce del progetto non supportato");
    if(![obj[@"strips"] isKindOfClass:[NSDictionary class]])throw std::runtime_error("Mixer mancante nel progetto");
    original=std::move(source);working=std::move(next);return obj;
}
