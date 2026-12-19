#pragma once
#include "AudioTime.hpp"
#include "Regions.hpp"
#import <AVFoundation/AVFoundation.h>
#include <atomic>
using ciapo::audio::TempoClock;
static const NSUInteger AUDIO_CAP=200*1024*1024;
static NSURL* mediaTemp(NSString*ext){
    NSString*dir=[NSTemporaryDirectory() stringByAppendingPathComponent:@"Ciapò Studio Media"];
    [[NSFileManager defaultManager]createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:@{NSFilePosixPermissions:@0700} error:NULL];
    return [NSURL fileURLWithPath:[dir stringByAppendingPathComponent:[NSUUID.UUID.UUIDString stringByAppendingPathExtension:ext.length?ext:@"wav"]]];
}
static NSString* audioSuffix(NSURL*u){NSString*s=u.pathExtension.lowercaseString;if([@[@"wav",@"aiff",@"aif",@"mp3",@"m4a",@"caf",@"flac",@"aac"]containsObject:s])return s;return @"wav";}
@interface AudioClip:NSObject {
@public std::vector<float> peaks;
@public std::array<std::vector<float>,2> channelPeaks;
@public ciapo::region::AudioRegions regions;
    double _startSeconds;
}
@property(nonatomic,strong) NSURL*url;
@property(nonatomic,copy) NSString*name;
@property(nonatomic,strong) AVAudioFile*file;
@property(nonatomic,strong) AVAudioPlayerNode*player;
@property(nonatomic,strong) AVAudioMixerNode*converter;
@property(nonatomic) double startSeconds;
@property(nonatomic) NSUInteger byteSize;
- (instancetype)initWithManagedURL:(NSURL*)url name:(NSString*)name start:(double)start error:(NSError**)error;
- (double)duration;
- (double)endSeconds;
- (double)sourceDuration;
- (BOOL)scheduleFrom:(double)cursor engineRate:(double)rate;
@end
@implementation AudioClip
- (instancetype)initWithManagedURL:(NSURL*)url name:(NSString*)name start:(double)start error:(NSError**)error{
    if(!(self=[super init]))return nil;_url=url;_name=name.length?name:@"Audio";_startSeconds=start;NSNumber*n=nil;[url getResourceValue:&n forKey:NSURLFileSizeKey error:NULL];_byteSize=n.unsignedIntegerValue;
    _file=[[AVAudioFile alloc]initForReading:url commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:error];
    if(!_file||_file.length<=0||_file.processingFormat.channelCount<1||_file.processingFormat.channelCount>2||_file.processingFormat.sampleRate<=0||_file.length>UINT32_MAX||_file.length/_file.processingFormat.sampleRate>7200||!_byteSize||_byteSize>AUDIO_CAP){
        if(error&&!*error)*error=[NSError errorWithDomain:@"CiapoAudio" code:1 userInfo:@{NSLocalizedDescriptionKey:@"Audio non valido: mono/stereo, massimo 2 ore e 200 MB"}];return nil;
    }
    _player=[AVAudioPlayerNode new];_converter=[AVAudioMixerNode new];peaks.assign(640,0);for(auto&lane:channelPeaks)lane.assign(peaks.size(),0);AVAudioPCMBuffer*b=[[AVAudioPCMBuffer alloc]initWithPCMFormat:_file.processingFormat frameCapacity:8192];
    AVAudioFramePosition pos=0;while(pos<_file.length){AVAudioFrameCount count=(AVAudioFrameCount)std::min<AVAudioFramePosition>(8192,_file.length-pos);if(![_file readIntoBuffer:b frameCount:count error:error])return nil;if(!b.frameLength)break;float*const*data=b.floatChannelData;if(!data)break;
        for(AVAudioFrameCount i=0;i<b.frameLength;i++){
            size_t bin=std::min<size_t>(peaks.size()-1,(size_t)((long double)(pos+i)*peaks.size()/_file.length));
            for(int ch=0;ch<2;ch++){
                float value=data[std::min<AVAudioChannelCount>(ch,b.format.channelCount-1)][i];
                if(std::isfinite(value)){float level=std::min(1.f,std::abs(value));channelPeaks[ch][bin]=std::max(channelPeaks[ch][bin],level);peaks[bin]=std::max(peaks[bin],level);}
            }
        }
        pos+=b.frameLength;
    }_file.framePosition=0;regions={{start,0,_file.length}};return self;
}
- (void)dealloc{[_player stop];if(_url)[[NSFileManager defaultManager]removeItemAtURL:_url error:NULL];}
- (double)sourceDuration{return _file.length/_file.processingFormat.sampleRate;}
- (double)startSeconds{return regions.empty()?_startSeconds:regions.front().at;}
- (void)setStartSeconds:(double)start{double delta=start-self.startSeconds;for(auto&r:regions)r.at+=delta;_startSeconds=start;}
- (double)endSeconds{double end=0;for(auto&r:regions)end=std::max(end,r.end(_file.processingFormat.sampleRate));return end;}
- (double)duration{return regions.empty()?0:std::max(0.,self.endSeconds-self.startSeconds);}
- (BOOL)scheduleFrom:(double)cursor engineRate:(double)rate{
    [_player stop];_file.framePosition=0;BOOL scheduled=NO;double playerRate=_file.processingFormat.sampleRate;(void)rate;
    for(auto&r:regions){auto s=ciapo::audio::segment(cursor,r.at,r.count,playerRate);if(!s.count)continue;AVAudioTime*t=[AVAudioTime timeWithSampleTime:(AVAudioFramePosition)llround(s.delay*playerRate) atRate:playerRate];[_player scheduleSegment:_file startingFrame:r.first+s.startFrame frameCount:(AVAudioFrameCount)s.count atTime:t completionHandler:nil];scheduled=YES;}
    return scheduled;
}

@end
// A mono microphone still yields an editable stereo file (dual mono). Real stereo
// is preserved when the input device supplies two distinct channels.
static NSURL* stereoVoiceFile(NSURL*url,NSError**error){
    AVAudioFile*inFile=[[AVAudioFile alloc]initForReading:url commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:error];
    if(!inFile)return nil;if(inFile.processingFormat.channelCount==2)return url;if(inFile.processingFormat.channelCount!=1)return nil;
    double rate=inFile.processingFormat.sampleRate;AVAudioFormat*fmt=[[AVAudioFormat alloc]initStandardFormatWithSampleRate:rate channels:2];
    NSURL*outURL=mediaTemp(@"wav");NSDictionary*settings=@{AVFormatIDKey:@(kAudioFormatLinearPCM),AVSampleRateKey:@(rate),AVNumberOfChannelsKey:@2,AVLinearPCMBitDepthKey:@16,AVLinearPCMIsFloatKey:@NO};
    AVAudioFile*outFile=[[AVAudioFile alloc]initForWriting:outURL settings:settings commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:error];
    if(!outFile)return nil;
    AVAudioPCMBuffer*a=[[AVAudioPCMBuffer alloc]initWithPCMFormat:inFile.processingFormat frameCapacity:4096],*b=[[AVAudioPCMBuffer alloc]initWithPCMFormat:fmt frameCapacity:4096];BOOL ok=YES;
    while(inFile.framePosition<inFile.length){if(![inFile readIntoBuffer:a error:error]){ok=NO;break;}if(!a.frameLength)break;b.frameLength=a.frameLength;for(int c=0;c<2;c++)memcpy(b.floatChannelData[c],a.floatChannelData[0],a.frameLength*sizeof(float));if(![outFile writeFromBuffer:b error:error]){ok=NO;break;}}
    outFile=nil;if(!ok){[[NSFileManager defaultManager]removeItemAtURL:outURL error:NULL];return nil;}return outURL;
}
static AudioClip* copyClip(NSURL*source,NSString*name,double offset,NSError**error){
    NSNumber*size=nil;[source getResourceValue:&size forKey:NSURLFileSizeKey error:error];if(!size||!size.unsignedIntegerValue||size.unsignedIntegerValue>AUDIO_CAP)return nil;
    NSURL*dest=mediaTemp(audioSuffix(source));if(![[NSFileManager defaultManager]copyItemAtURL:source toURL:dest error:error])return nil;
    AudioClip*c=[[AudioClip alloc]initWithManagedURL:dest name:name start:offset error:error];if(!c)[[NSFileManager defaultManager]removeItemAtURL:dest error:NULL];return c;
}
// Merge distinct media into a managed stereo carrier without modifying original files.
// Destination sample indices remain unchanged; incoming slices receive new offsets.
static BOOL appendAudioFrames(AVAudioFile*inFile,AVAudioFile*outFile,int64_t first,int64_t frames,AVAudioFormat*fmt,NSError**error){
    inFile.framePosition=first;AVAudioPCMBuffer*input=[[AVAudioPCMBuffer alloc]initWithPCMFormat:inFile.processingFormat frameCapacity:4096];
    AVAudioPCMBuffer*out=[[AVAudioPCMBuffer alloc]initWithPCMFormat:fmt frameCapacity:4096];int64_t left=frames;
    if(fabs(inFile.processingFormat.sampleRate-fmt.sampleRate)<.01){
        while(left>0){AVAudioFrameCount n=(AVAudioFrameCount)std::min<int64_t>(4096,left);if(![inFile readIntoBuffer:input frameCount:n error:error]||!input.frameLength)return NO;out.frameLength=input.frameLength;for(AVAudioChannelCount ch=0;ch<fmt.channelCount;ch++){if(fmt.channelCount==1&&input.format.channelCount>1){for(AVAudioFrameCount i=0;i<out.frameLength;i++)out.floatChannelData[0][i]=.5f*(input.floatChannelData[0][i]+input.floatChannelData[1][i]);}else memcpy(out.floatChannelData[ch],input.floatChannelData[std::min<AVAudioChannelCount>(ch,inFile.processingFormat.channelCount-1)],out.frameLength*sizeof(float));}if(![outFile writeFromBuffer:out error:error])return NO;left-=input.frameLength;}return YES;
    }
    AVAudioConverter*converter=[[AVAudioConverter alloc]initFromFormat:inFile.processingFormat toFormat:fmt];if(!converter)return NO;
    __block int64_t remain=frames;__block BOOL failed=NO;AVAudioConverterInputBlock block=^AVAudioBuffer*(AVAudioPacketCount packets,AVAudioConverterInputStatus*status){
        if(remain<=0){*status=AVAudioConverterInputStatus_EndOfStream;return nil;}
        AVAudioFrameCount n=(AVAudioFrameCount)std::min<int64_t>(std::min<AVAudioPacketCount>(4096,packets),remain);NSError*e=nil;
        if(!n||![inFile readIntoBuffer:input frameCount:n error:&e]||!input.frameLength){failed=YES;*status=AVAudioConverterInputStatus_EndOfStream;return nil;}
        remain-=input.frameLength;*status=AVAudioConverterInputStatus_HaveData;return input;
    };
    int idle=0;while(!failed&&idle<4){out.frameLength=0;AVAudioConverterOutputStatus status=[converter convertToBuffer:out error:error withInputFromBlock:block];if(status==AVAudioConverterOutputStatus_Error)return NO;if(out.frameLength){if(![outFile writeFromBuffer:out error:error])return NO;idle=0;}else idle++;if(status==AVAudioConverterOutputStatus_EndOfStream)return !failed&&remain==0;}
    return NO;
}
static AudioClip* mergeAudioMedia(AudioClip*target,AudioClip*source,const ciapo::region::AudioRegions&slice,double at,double length,NSUInteger budget,NSError**error){
    if(!target||!source||slice.empty()||length<=0)return nil;
    double rate=target.file.processingFormat.sampleRate,srcRate=source.file.processingFormat.sampleRate;
    int64_t estimated=target.file.length;for(auto&r:slice)estimated+=llround(r.count*rate/srcRate)+4096;
    if(estimated<=0||estimated>(int64_t)(budget>4096?(budget-4096)/6:0))return nil;
    AVAudioFormat*fmt=[[AVAudioFormat alloc]initStandardFormatWithSampleRate:rate channels:2];NSURL*url=mediaTemp(@"wav");
    NSDictionary*settings=@{AVFormatIDKey:@(kAudioFormatLinearPCM),AVSampleRateKey:@(rate),AVNumberOfChannelsKey:@2,AVLinearPCMBitDepthKey:@24,AVLinearPCMIsFloatKey:@NO};
    AVAudioFile*out=[[AVAudioFile alloc]initForWriting:url settings:settings commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:error];if(!out)return nil;
    BOOL ok=appendAudioFrames(target.file,out,0,target.file.length,fmt,error);
    auto regions=ciapo::region::eraseAudio(target->regions,at,at+length,rate);
    if(ok)for(auto&r:slice){int64_t frame=out.framePosition;if(!appendAudioFrames(source.file,out,r.first,r.count,fmt,error)){ok=NO;break;}int64_t count=out.framePosition-frame;if(count<=0){ok=NO;break;}regions.push_back({at+r.at,frame,count});}
    out=nil;if(!ok){[[NSFileManager defaultManager]removeItemAtURL:url error:NULL];return nil;}
    AudioClip*c=[[AudioClip alloc]initWithManagedURL:url name:target.name start:0 error:error];
    if(!c||c.byteSize>budget)return nil;ciapo::region::validate(regions,c.file.length,rate);c->regions=std::move(regions);return c;
}
static NSDictionary* audioRecords(NSDictionary<NSNumber*,AudioClip*>*clips){
    NSMutableDictionary*result=[NSMutableDictionary dictionary];NSUInteger total=0;for(NSNumber*i in clips){AudioClip*c=clips[i];NSData*d=[NSData dataWithContentsOfURL:c.url options:NSDataReadingMappedIfSafe error:NULL];if(!d.length||d.length>AUDIO_CAP-total)throw std::runtime_error("Supporti audio troppo grandi o mancanti (massimo 200 MB per progetto)");total+=d.length;NSMutableArray*regions=[NSMutableArray array];for(auto&r:c->regions)[regions addObject:@{@"at":@(r.at),@"first":@(r.first),@"count":@(r.count)}];result[i.stringValue]=@{@"data":d,@"name":c.name,@"ext":audioSuffix(c.url),@"start":@(c.startSeconds),@"regions":regions};}return result;
}
static NSMutableDictionary<NSNumber*,AudioClip*>* restoreAudio(id obj,const Midi&m){
    NSMutableDictionary*r=[NSMutableDictionary dictionary];if(!obj)return r;if(![obj isKindOfClass:[NSDictionary class]]||[obj count]>16)throw std::runtime_error("Archivio audio non valido");
    NSUInteger total=0;for(id k in obj){if(![k isKindOfClass:[NSString class]])throw std::runtime_error("Indice audio non valido");NSScanner*s=[NSScanner scannerWithString:k];NSInteger i;if(![s scanInteger:&i]||!s.isAtEnd||i<0||i>=(NSInteger)m.tracks.size()||!m.tracks[i].musical()||!m.tracks[i].notes().empty()||r[@(i)])throw std::runtime_error("Traccia audio incoerente");
        id rec=obj[k];if(![rec isKindOfClass:[NSDictionary class]])throw std::runtime_error("Metadati audio non validi");NSData*d=rec[@"data"];NSString*ext=rec[@"ext"],*name=rec[@"name"];if(![d isKindOfClass:[NSData class]]||!d.length||d.length>AUDIO_CAP-total||![ext isKindOfClass:[NSString class]]||![@[@"wav",@"aiff",@"aif",@"mp3",@"m4a",@"caf",@"flac",@"aac"]containsObject:ext]||![name isKindOfClass:[NSString class]])throw std::runtime_error("Supporto audio mancante o troppo grande");
        total+=d.length;double offset=projectNumber(rec,@"start",0,-7200,7200);NSURL*u=mediaTemp(ext);NSError*e=nil;if(![d writeToURL:u options:NSDataWritingAtomic error:&e])throw std::runtime_error("Impossibile estrarre l'audio del progetto");
        AudioClip*c=[[AudioClip alloc]initWithManagedURL:u name:name start:offset error:&e];if(!c){[[NSFileManager defaultManager]removeItemAtURL:u error:NULL];throw std::runtime_error("File audio del progetto non leggibile");}id rr=rec[@"regions"];if(rr){if(![rr isKindOfClass:[NSArray class]]||[rr count]>4096)throw std::runtime_error("Archivio regioni audio non valido");ciapo::region::AudioRegions list;for(id item in rr){if(![item isKindOfClass:[NSDictionary class]]||![item[@"at"] isKindOfClass:[NSNumber class]]||![item[@"first"] isKindOfClass:[NSNumber class]]||![item[@"count"] isKindOfClass:[NSNumber class]])throw std::runtime_error("Regione audio non valida");list.push_back({[item[@"at"] doubleValue],[item[@"first"] longLongValue],[item[@"count"] longLongValue]});}ciapo::region::validate(list,c.file.length,c.file.processingFormat.sampleRate);c->regions=std::move(list);}r[@(i)]=c;
    }return r;
}
// Write bounded WAV frames captured from the real master mixer. Callback only
// writes an existing PCM buffer; close/remove the tap before freeing the file.
@interface MixCapture:NSObject {
@public std::atomic<int64_t> written;
@public std::atomic<bool> failed;
@public std::atomic<bool> armed;
}
@property(nonatomic,strong) AVAudioFile*file;
@property(nonatomic) int64_t limit;
@property(nonatomic,strong) NSURL*url;
- (instancetype)initWithURL:(NSURL*)u format:(AVAudioFormat*)fmt duration:(double)duration error:(NSError**)error;
- (void)consume:(AVAudioPCMBuffer*)buffer;
@end
@implementation MixCapture
- (instancetype)initWithURL:(NSURL*)u format:(AVAudioFormat*)fmt duration:(double)duration error:(NSError**)error{
    if(!(self=[super init]))return nil;written=0;failed=false;armed=false;_url=u;_limit=llround(duration*fmt.sampleRate);
    NSDictionary*settings=@{AVFormatIDKey:@(kAudioFormatLinearPCM),AVSampleRateKey:@(fmt.sampleRate),AVNumberOfChannelsKey:@(fmt.channelCount),AVLinearPCMBitDepthKey:@24,AVLinearPCMIsFloatKey:@NO,AVLinearPCMIsBigEndianKey:@NO,AVLinearPCMIsNonInterleaved:@NO};
    _file=[[AVAudioFile alloc]initForWriting:u settings:settings commonFormat:fmt.commonFormat interleaved:fmt.isInterleaved error:error];return _file?self:nil;
}
- (void)consume:(AVAudioPCMBuffer*)b{
    if(failed.load())return;int64_t remain=_limit-written.load();if(remain<=0)return;AVAudioFrameCount orig=b.frameLength;AVAudioFrameCount n=(AVAudioFrameCount)std::min<int64_t>(remain,orig);if(!n)return;b.frameLength=n;NSError*e=nil;BOOL ok=[_file writeFromBuffer:b error:&e];b.frameLength=orig;if(ok)written.fetch_add(n);else failed=true;
}
@end

// Analyse the first 90 seconds of selected media without disturbing the live player.
static ciapo::tempo::Estimate estimateAudioTempo(AudioClip*c,NSError**error){
    AVAudioFile*f=[[AVAudioFile alloc]initForReading:c.url commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:error];if(!f)return {};double rate=f.processingFormat.sampleRate;int hop=std::max(1,(int)llround(rate/100.));AVAudioPCMBuffer*b=[[AVAudioPCMBuffer alloc]initWithPCMFormat:f.processingFormat frameCapacity:4096];std::vector<double>energy;double sum=0;int count=0;if(!c->regions.empty())f.framePosition=c->regions.front().first;int64_t remaining=std::min<int64_t>(f.length-f.framePosition,llround(rate*90));if(!c->regions.empty())remaining=std::min(remaining,c->regions.front().count);while(remaining>0){if(![f readIntoBuffer:b frameCount:(AVAudioFrameCount)std::min<int64_t>(remaining,4096) error:error]||!b.frameLength)return {};for(AVAudioFrameCount i=0;i<b.frameLength;i++){for(AVAudioChannelCount k=0;k<b.format.channelCount;k++){double x=b.floatChannelData[k][i];if(std::isfinite(x))sum+=x*x;}if(++count==hop){energy.push_back(sum/(hop*b.format.channelCount));sum=0;count=0;}}remaining-=b.frameLength;}return ciapo::tempo::estimate(energy,rate/hop);
}
