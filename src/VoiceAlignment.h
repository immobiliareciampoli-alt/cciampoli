#pragma once
// Convert recognition timestamps (source seconds) into measures of the current
// tempo map, taking account of every non-destructive audio region.
static NSString* alignedVoiceText(NSArray*parts,const Midi&m,AudioClip*clip,double offset){
    auto bars=measures(m);if(bars.empty())return @"";
    NSMutableArray<NSDictionary*>*events=[NSMutableArray array];
    double rate=clip?clip.file.processingFormat.sampleRate:0;
    for(id raw in parts){
        if(![raw isKindOfClass:[NSDictionary class]]||![raw[@"text"] isKindOfClass:[NSString class]]||![raw[@"start"] isKindOfClass:[NSNumber class]])continue;
        NSString*str=raw[@"text"];double a=[raw[@"start"] doubleValue],z=[raw[@"end"] isKindOfClass:[NSNumber class]]?[raw[@"end"] doubleValue]:a;
        if(!std::isfinite(a)||!std::isfinite(z)||a<0||z<a)continue;
        NSMutableArray<NSString*>*words=[NSMutableArray array];for(NSString*w in [str componentsSeparatedByCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]])if(w.length)[words addObject:w];
        for(NSUInteger i=0;i<words.count;i++){
            // Word-timed local results have one word. AI phrase timings are divided
            // approximately within the returned interval, not claimed as word timing.
            double t=a+(z-a)*(double)i/std::max<NSUInteger>(1,words.count);
            if(clip){for(auto&r:clip->regions){double first=r.first/rate,last=(r.first+r.count)/rate;if(t>=first&&t<last){double pos=r.at+t-first+offset;if(pos>=0)[events addObject:@{@"at":@(pos),@"word":words[i]}];}}}
            else if(t+offset>=0)[events addObject:@{@"at":@(t+offset),@"word":words[i]}];
        }
    }
    [events sortUsingComparator:^NSComparisonResult(NSDictionary*a,NSDictionary*b){return [a[@"at"] compare:b[@"at"]];}];
    NSMutableDictionary<NSNumber*,NSMutableArray<NSString*>*>*lines=[NSMutableDictionary dictionary];NSInteger last=-1;
    for(NSDictionary*r in events){size_t bar=ciapo::edit::barAtSeconds(m,bars,[r[@"at"] doubleValue]);if(bar>=bars.size()||bar>=4096)continue;NSNumber*k=@(bar);if(!lines[k])lines[k]=[NSMutableArray array];[lines[k] addObject:r[@"word"]];last=std::max<NSInteger>(last,bar);}
    NSMutableArray*out=[NSMutableArray array];for(NSInteger i=0;i<=last;i++)[out addObject:lines[@(i)]?[lines[@(i)] componentsJoinedByString:@" "]:@""];
    return [out componentsJoinedByString:@"\n"];
}
// Convert one source interval to a small mono PCM file; timestamps from a
// recognition request remain relative to its first original sample.
static NSURL* voiceAnalysisChunk(AVAudioFile*inFile,int64_t first,int64_t count,NSError**error){
    if(!inFile||first<0||count<=0||first+count>inFile.length)return nil;
    AVAudioFormat*fmt=[[AVAudioFormat alloc]initStandardFormatWithSampleRate:16000 channels:1];NSURL*url=mediaTemp(@"wav");
    NSDictionary*settings=@{AVFormatIDKey:@(kAudioFormatLinearPCM),AVSampleRateKey:@16000,AVNumberOfChannelsKey:@1,AVLinearPCMBitDepthKey:@16,AVLinearPCMIsFloatKey:@NO};
    AVAudioFile*out=[[AVAudioFile alloc]initForWriting:url settings:settings commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:error];if(!out)return nil;
    BOOL ok=appendAudioFrames(inFile,out,first,count,fmt,error);out=nil;if(!ok){[[NSFileManager defaultManager]removeItemAtURL:url error:NULL];return nil;}return url;
}
static NSURL* voiceAnalysisFile(NSURL*source,NSError**error){
    AVAudioFile*inFile=[[AVAudioFile alloc]initForReading:source commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:error];if(!inFile)return nil;
    if(inFile.length/inFile.processingFormat.sampleRate>720){if(error)*error=[NSError errorWithDomain:@"CiapoVoice" code:1 userInfo:@{NSLocalizedDescriptionKey:@"Analizza una voce isolata di massimo 12 minuti alla volta."}];return nil;}
    return voiceAnalysisChunk(inFile,0,inFile.length,error);
}
