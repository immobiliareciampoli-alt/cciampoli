#pragma once
#include "TempoSync.hpp"
static NSError* syncError(NSString*message){return [NSError errorWithDomain:@"Ciapò Tempo" code:1 userInfo:@{NSLocalizedDescriptionKey:message?:@"Sincronizzazione non riuscita"}];}
static BOOL appendTimeStretch(AVAudioFile*inFile,AVAudioFile*outFile,const ciapo::sync::Chunk&c,NSError**error){
    AVAudioFormat*fmt=inFile.processingFormat;double rate=fmt.sampleRate;
    if(c.count==c.destFrames)return appendAudioFrames(inFile,outFile,c.first,c.count,fmt,error);
    AVAudioEngine*engine=[AVAudioEngine new];AVAudioPlayerNode*player=[AVAudioPlayerNode new];AVAudioUnitTimePitch*pitch=[AVAudioUnitTimePitch new];
    BOOL ok=NO;@try{
        [engine attachNode:player];[engine attachNode:pitch];[engine connect:player to:pitch format:fmt];[engine connect:pitch to:engine.mainMixerNode format:fmt];
        pitch.pitch=0;pitch.rate=(float)((double)c.count/c.destFrames);pitch.overlap=8;
        if(![engine enableManualRenderingMode:AVAudioEngineManualRenderingModeOffline format:fmt maximumFrameCount:4096 error:error])return NO;
        if(![engine startAndReturnError:error])return NO;
        // A little source context before/after the region avoids time-pitch startup
        // artifacts at internal anchors; discard the corresponding output context.
        int64_t pre=std::min<int64_t>(c.first,llround(.15*rate)),post=std::min<int64_t>(inFile.length-c.first-c.count,llround(.15*rate));
        if(c.count+pre+post>UINT32_MAX){if(error)*error=syncError(@"Regione troppo lunga");return NO;}
        [player scheduleSegment:inFile startingFrame:c.first-pre frameCount:(AVAudioFrameCount)(c.count+pre+post) atTime:nil completionHandler:nil];[player play];
        int64_t skip=llround(pre/pitch.rate),remaining=c.destFrames;AVAudioPCMBuffer*b=[[AVAudioPCMBuffer alloc]initWithPCMFormat:fmt frameCapacity:4096];AVAudioPCMBuffer*w=[[AVAudioPCMBuffer alloc]initWithPCMFormat:fmt frameCapacity:4096];int attempts=0;
        while(remaining>0){
            AVAudioFrameCount count=(AVAudioFrameCount)std::min<int64_t>(4096,skip+remaining);auto status=[engine renderOffline:count toBuffer:b error:error];
            if(status==AVAudioEngineManualRenderingStatusCannotDoInCurrentContext||status==AVAudioEngineManualRenderingStatusInsufficientDataFromInputNode){if(++attempts>200){if(error)*error=syncError(@"Time Pitch non pronto");return NO;}continue;}
            if(status!=AVAudioEngineManualRenderingStatusSuccess||!b.frameLength){if(error&&!*error)*error=syncError(@"Rendering Time Pitch interrotto");return NO;}attempts=0;
            AVAudioFrameCount first=(AVAudioFrameCount)std::min<int64_t>(skip,b.frameLength);skip-=first;AVAudioFrameCount n=(AVAudioFrameCount)std::min<int64_t>(remaining,b.frameLength-first);if(!n)continue;
            w.frameLength=n;for(AVAudioChannelCount ch=0;ch<fmt.channelCount;ch++)memcpy(w.floatChannelData[ch],b.floatChannelData[ch]+first,n*sizeof(float));if(![outFile writeFromBuffer:w error:error])return NO;remaining-=n;
        }ok=YES;
    }@catch(NSException*x){if(error)*error=syncError(x.reason);}@finally{[player stop];[engine stop];if(engine.isInManualRenderingMode)[engine disableManualRenderingMode];}return ok;
}
static AudioClip* stretchedClip(AudioClip*source,const ciapo::sync::Map&map,NSUInteger allowance,NSError**error){
    AVAudioFile*inFile=[[AVAudioFile alloc]initForReading:source.url commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:error];if(!inFile)return nil;
    AVAudioFormat*fmt=inFile.processingFormat;auto plan=ciapo::sync::plan(source->regions,fmt.sampleRate,map);if(plan.empty()){if(error)*error=syncError(@"Nessuna regione da adattare");return nil;}
    int64_t frames=0;for(auto&c:plan)frames+=c.destFrames;if(frames<=0||frames>UINT32_MAX||frames/fmt.sampleRate>7200||(long double)frames*fmt.channelCount*3+4096>allowance){if(error)*error=syncError(@"La copia audio supera il limite di spazio del progetto");return nil;}
    NSURL*u=mediaTemp(@"wav");NSDictionary*settings=@{AVFormatIDKey:@(kAudioFormatLinearPCM),AVSampleRateKey:@(fmt.sampleRate),AVNumberOfChannelsKey:@(fmt.channelCount),AVLinearPCMBitDepthKey:@24,AVLinearPCMIsFloatKey:@NO,AVLinearPCMIsBigEndianKey:@NO};
    AVAudioFile*outFile=[[AVAudioFile alloc]initForWriting:u settings:settings commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:error];if(!outFile)return nil;
    ciapo::region::AudioRegions regions;int64_t at=0;for(auto&c:plan){if(!appendTimeStretch(inFile,outFile,c,error)){outFile=nil;[[NSFileManager defaultManager]removeItemAtURL:u error:NULL];return nil;}regions.push_back({c.at,at,c.destFrames});at+=c.destFrames;}
    outFile=nil;AudioClip*clip=[[AudioClip alloc]initWithManagedURL:u name:source.name start:regions.front().at error:error];if(!clip){[[NSFileManager defaultManager]removeItemAtURL:u error:NULL];return nil;}
    ciapo::region::validate(regions,clip.file.length,fmt.sampleRate);clip->regions=std::move(regions);return clip;
}
