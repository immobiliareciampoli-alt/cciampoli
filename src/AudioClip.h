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
    _player=[AVAudioPlayerNode new];_converter=[AVAudioMixerNode new];peaks.assign(640,0);AVAudioPCMBuffer*b=[[AVAudioPCMBuffer alloc]initWithPCMFormat:_file.processingFormat frameCapacity:8192];
    AVAudioFramePosition pos=0;while(pos<_file.length){AVAudioFrameCount count=(AVAudioFrameCount)std::min<AVAudioFramePosition>(8192,_file.length-pos);if(![_file readIntoBuffer:b frameCount:count error:error])return nil;if(!b.frameLength)break;float*const*data=b.floatChannelData;if(!data)break;
        for(AVAudioFrameCount i=0;i<b.frameLength;i++){size_t bin=std::min<size_t>(peaks.size()-1,(size_t)((long double)(pos+i)*peaks.size()/_file.length));for(AVAudioChannelCount c=0;c<b.format.channelCount;c++)if(std::isfinite(data[c][i]))peaks[bin]=std::max(peaks[bin],std::min(1.f,std::abs(data[c][i])));}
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
    [_player stop];BOOL scheduled=NO;double playerRate=_file.processingFormat.sampleRate;(void)rate;
    for(auto&r:regions){auto s=ciapo::audio::segment(cursor,r.at,r.count,playerRate);if(!s.count)continue;AVAudioTime*t=[AVAudioTime timeWithSampleTime:(AVAudioFramePosition)llround(s.delay*playerRate) atRate:playerRate];[_player scheduleSegment:_file startingFrame:r.first+s.startFrame frameCount:(AVAudioFrameCount)s.count atTime:t completionHandler:nil];scheduled=YES;}
    return scheduled;
}

@end
static AudioClip* copyClip(NSURL*source,NSString*name,double offset,NSError**error){
    NSNumber*size=nil;[source getResourceValue:&size forKey:NSURLFileSizeKey error:error];if(!size||!size.unsignedIntegerValue||size.unsignedIntegerValue>AUDIO_CAP)return nil;
    NSURL*dest=mediaTemp(audioSuffix(source));if(![[NSFileManager defaultManager]copyItemAtURL:source toURL:dest error:error])return nil;
    AudioClip*c=[[AudioClip alloc]initWithManagedURL:dest name:name start:offset error:error];if(!c)[[NSFileManager defaultManager]removeItemAtURL:dest error:NULL];return c;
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
