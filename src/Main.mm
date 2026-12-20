#import <Cocoa/Cocoa.h>
#import <mach/mach_time.h>
#import <QuartzCore/QuartzCore.h>
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreAudioKit/CoreAudioKit.h>
#import <Speech/Speech.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <atomic>
#include "Midi.hpp"
#include "Edit.hpp"
#include "Tempo.hpp"
using namespace ciapo;

static NSColor *rgb(int r,int g,int b){return [NSColor colorWithSRGBRed:r/255.0 green:g/255.0 blue:b/255.0 alpha:1];}
static NSColor *ink(){return rgb(237,236,231);}
static NSColor *dim(){return rgb(151,159,165);}
static NSColor *accent(){return rgb(148,179,164);}
static NSColor *panel(){return rgb(35,40,47);}
static NSColor *trackColor(NSUInteger i){NSArray *colors=@[accent(),rgb(139,160,180),rgb(177,151,179),rgb(196,162,122),rgb(167,178,132),rgb(182,140,145)];return colors[i%colors.count];}
static NSTextField *label(NSString *s,NSRect f,CGFloat size,NSColor *color,NSFontWeight weight=NSFontWeightRegular){NSTextField *v=[NSTextField labelWithString:s];v.frame=f;v.font=[NSFont systemFontOfSize:size weight:weight];v.textColor=color;v.lineBreakMode=NSLineBreakByTruncatingTail;return v;}
static NSButton *btn(NSString *s,NSRect f,id target,SEL action){NSButton *v=[NSButton buttonWithTitle:s target:target action:action];v.frame=f;v.bezelStyle=NSBezelStyleRounded;return v;}
static NSView *box(NSRect f,NSColor *c){NSView *v=[[NSView alloc]initWithFrame:f];v.wantsLayer=YES;v.layer.backgroundColor=c.CGColor;v.layer.cornerRadius=9;return v;}
static NSString *ns(const std::string&s){NSString *v=[[NSString alloc]initWithBytes:s.data() length:s.size() encoding:NSUTF8StringEncoding];return v?:@"Traccia";}
static NSData *dataFor(const Midi &m,bool playback=false){auto d=write(m,playback);return [NSData dataWithBytes:d.data() length:d.size()];}
static NSString *trackName(const Midi&m,size_t i){auto n=m.tracks[i].name();return n.empty()?[NSString stringWithFormat:@"Traccia %lu",(unsigned long)i+1]:ns(n);}
static AudioComponentDescription auDescription(OSType type,OSType subtype,OSType manufacturer=kAudioUnitManufacturer_Apple){AudioComponentDescription d={};d.componentType=type;d.componentSubType=subtype;d.componentManufacturer=manufacturer;return d;}
static bool setParam(AVAudioUnit *u,AudioUnitParameterID id,Float32 value){return u&&AudioUnitSetParameter(u.audioUnit,id,kAudioUnitScope_Global,0,value,0)==noErr;}
static AVAudioUnit *defaultInstrument(){AudioComponentDescription d=auDescription(kAudioUnitType_MusicDevice,kAudioUnitSubType_DLSSynth);if(!AudioComponentFindNext(NULL,&d))return nil;return [[AVAudioUnitMIDIInstrument alloc]initWithAudioComponentDescription:d];}
static AVAudioUnitEffect *newCompressor(){AudioComponentDescription d=auDescription(kAudioUnitType_Effect,kAudioUnitSubType_DynamicsProcessor);if(!AudioComponentFindNext(NULL,&d))return nil;return [[AVAudioUnitEffect alloc]initWithAudioComponentDescription:d];}
static NSTimeInterval secondsAt(const Midi&m,double beats){auto t=m.tempos();Tick end=std::max<Tick>(0,llround(beats*m.ppq)),prev=0;double seconds=0;int tempo=500000;for(auto&p:t){if(p.first>end)break;seconds+=(double)(p.first-prev)/m.ppq*tempo/1e6;tempo=p.second;prev=p.first;}return seconds+(double)(end-prev)/m.ppq*tempo/1e6;}

@interface ChannelStrip : NSObject { @public std::atomic<float> peakL,peakR; }
@property(nonatomic) BOOL meterTap;
@property(nonatomic,strong) AVAudioUnit *instrument;
@property(nonatomic,strong) AVAudioUnitEQ *eq;
@property(nonatomic,strong) AVAudioUnitEffect *compressor;
@property(nonatomic,strong) AVAudioUnit *insert; // legacy project slot
@property(nonatomic,strong) NSMutableArray<AVAudioUnit*> *fx;
@property(nonatomic,strong) NSMutableArray<NSNumber*> *fxEnabled;
@property(nonatomic,strong) AVAudioMixerNode *mixer;
@property(nonatomic,strong) AVAudioUnitEQ *fader;
@property(nonatomic) float gainDB,pan,low,mid,high,threshold,headroom,makeup,attack,releaseTime;
@property(nonatomic) BOOL eqOn,compOn,solo,insertOn;
- (void)applyVolume:(BOOL)audible;
- (BOOL)applyEffects;
- (void)apply:(BOOL)audible;
@end
@implementation ChannelStrip
- (instancetype)init{if((self=[super init])){peakL.store(0);peakR.store(0);_gainDB=-3;_threshold=-18;_headroom=5;_makeup=0;_attack=.01;_releaseTime=.15;_eqOn=NO;_compOn=NO;_insertOn=YES;_fx=[NSMutableArray array];_fxEnabled=[NSMutableArray array];
    _eq=[[AVAudioUnitEQ alloc]initWithNumberOfBands:3];_eq.bands[0].filterType=AVAudioUnitEQFilterTypeLowShelf;_eq.bands[0].frequency=110;
    _eq.bands[1].filterType=AVAudioUnitEQFilterTypeParametric;_eq.bands[1].frequency=1000;_eq.bands[1].bandwidth=1.5;
    _eq.bands[2].filterType=AVAudioUnitEQFilterTypeHighShelf;_eq.bands[2].frequency=8000;
    for(AVAudioUnitEQFilterParameters *band in _eq.bands)band.bypass=NO;
    _compressor=newCompressor();_mixer=[AVAudioMixerNode new];
    _fader=[[AVAudioUnitEQ alloc]initWithNumberOfBands:1];_fader.bands[0].bypass=YES;_fader.bypass=NO;
}return self;}
// Keep upstream instruments, players and inserts rendering during any Solo/Mute.
- (void)applyVolume:(BOOL)audible{
    // Gain above unity belongs in a dB gain stage, not outputVolume (0…1).
    self.fader.globalGain=audible?self.gainDB:-96.f;
    self.mixer.outputVolume=audible?1.f:0.000001f;
    self.mixer.pan=self.pan;
}
- (BOOL)applyEffects{
    BOOL ok=YES;
    self.eq.bands[0].gain=self.low;self.eq.bands[1].gain=self.mid;self.eq.bands[2].gain=self.high;
    self.eq.bypass=!self.eqOn;
    if(self.compressor){
        bool params=true;
        params &= setParam(self.compressor,kDynamicsProcessorParam_Threshold,self.threshold);
        params &= setParam(self.compressor,kDynamicsProcessorParam_HeadRoom,self.headroom);
        params &= setParam(self.compressor,kDynamicsProcessorParam_OverallGain,self.makeup);
        params &= setParam(self.compressor,kDynamicsProcessorParam_AttackTime,self.attack);
        params &= setParam(self.compressor,kDynamicsProcessorParam_ReleaseTime,self.releaseTime);
        self.compressor.AUAudioUnit.shouldBypassEffect=!self.compOn;
        if(self.compOn&&!params)ok=NO;
    }
    // Handles both v2 and v3 AU effects, regardless of Objective-C wrapper class.
    if(self.insert){
        @try{self.insert.AUAudioUnit.shouldBypassEffect=!self.insertOn;}
        @catch(NSException*x){NSLog(@"Insert bypass failed: %@",x);ok=NO;}
    }
    for(NSUInteger j=0;j<self.fx.count;j++){
        @try{self.fx[j].AUAudioUnit.shouldBypassEffect=![self.fxEnabled[j] boolValue];}
        @catch(NSException*x){NSLog(@"FX bypass: %@",x);ok=NO;}
    }
    return ok;
}
- (void)apply:(BOOL)audible{[self applyVolume:audible];[self applyEffects];}

@end

// Connect an explicit stereo route end to end; no direct dry path to master.
static void connectStrip(AVAudioEngine*engine,ChannelStrip*s,AVAudioNode*source,AVAudioFormat*format){
    NSMutableArray<AVAudioNode*>*chain=[NSMutableArray arrayWithObjects:source,s.eq,nil];
    if(s.compressor)[chain addObject:s.compressor];
    if(s.insert)[chain addObject:s.insert];
    [chain addObjectsFromArray:s.fx];
    [chain addObject:s.fader];[chain addObject:s.mixer];
    for(AVAudioNode*n in chain)if(![engine.attachedNodes containsObject:n])[engine attachNode:n];
    for(NSUInteger j=1;j<chain.count;j++)[engine connect:chain[j-1] to:chain[j] format:format];
    [engine connect:s.mixer to:engine.mainMixerNode fromBus:0 toBus:engine.mainMixerNode.nextAvailableInputBus format:format];
}
static BOOL sendPianoMIDI(AVAudioUnit*u,int p,int c,int v,BOOL on){
    if(!u||p<0||p>127||c<0||c>15)return NO;UInt8 status=(on?0x90:0x80)|c,velocity=on?std::clamp(v,1,127):0;
    @try{
        if([u isKindOfClass:[AVAudioUnitMIDIInstrument class]]){AVAudioUnitMIDIInstrument*instrument=(AVAudioUnitMIDIInstrument*)u;if(on)[instrument startNote:p withVelocity:velocity onChannel:c];else [instrument stopNote:p onChannel:c];return YES;}
        AudioUnit au=u.audioUnit;if(au&&MusicDeviceMIDIEvent(au,status,p,velocity,0)==noErr)return YES;
        AUScheduleMIDIEventBlock schedule=u.AUAudioUnit.scheduleMIDIEventBlock;if(schedule){uint8_t bytes[]={status,(uint8_t)p,velocity};schedule(AUEventSampleTimeImmediate,0,3,bytes);return YES;}
    }@catch(NSException*x){NSLog(@"Piano preview: %@",x);}
    return NO;
}
static BOOL stripAudible(BOOL muted,BOOL solo,BOOL anySolo){return !muted&&(!anySolo||solo);}
#import "Project.h"
#import "AudioClip.h"
#include "TempoStretch.h"
#include "ExportTracks.hpp"
// Offline render queue: absolute project sample positions, including channel routing.
struct BounceEvent { int64_t frame; size_t track; Event event; };
@interface OfflineBounce:NSObject {
@public std::vector<BounceEvent> events; size_t next; int64_t written,limit; int retries;
}
@property(nonatomic,strong) AVAudioFile*file;
@property(nonatomic,strong) AVAudioPCMBuffer*buffer;
@property(nonatomic,strong) NSURL*url;
@property(nonatomic,strong) NSURL*destination;
@property(nonatomic,copy) NSString*formatName;
@property(nonatomic,strong) NSTimer*pump;
@end
@implementation OfflineBounce
@end
@interface OfflineStemBatch:NSObject{
@public std::vector<size_t> tracks;size_t index;NSInteger choice;
}
@property(nonatomic,strong) NSArray<NSURL*>*destinations;
@property(nonatomic,strong) NSURL*stagingURL;
@property(nonatomic,strong) NSURL*finalURL;
@end
@implementation OfflineStemBatch
@end

#include "ArrangementView.h"

#include "NotationView.h"
#include "VoiceAlignment.h"

@interface CiapoMeter:NSView
@property(nonatomic) float l,r;
@end
@implementation CiapoMeter
- (void)drawRect:(NSRect)dirty{(void)dirty;NSRect b=self.bounds;[rgb(29,32,34)setFill];[[NSBezierPath bezierPathWithRoundedRect:b xRadius:3 yRadius:3]fill];
    for(int ch=0;ch<2;ch++){float v=ch?self.r:self.l;double db=20*log10(std::max(1e-6f,v));CGFloat fill=std::clamp((db+60)/60.,0.,1.);CGFloat h=(b.size.height-5)/2;NSRect rail=NSMakeRect(2,2+(1-ch)*(h+1),std::max<CGFloat>(1,b.size.width-4),h);[rgb(54,58,60)setFill];[[NSBezierPath bezierPathWithRoundedRect:rail xRadius:2 yRadius:2]fill];NSRect level=rail;level.size.width*=fill;[(db> -3?rgb(196,158,113):rgb(137,166,151))setFill];if(level.size.width>0)[[NSBezierPath bezierPathWithRoundedRect:level xRadius:2 yRadius:2]fill];}
}
@end
@interface CiapoMixerList:NSView
@end
@implementation CiapoMixerList
- (BOOL)isFlipped{return YES;}
@end
// A persistent workspace surface with draggable separators, independent of AppKit's
// automatic split-view resizing (which can re-distribute panes during a drag).
@interface WorkspaceBody:NSView
@property(nonatomic,copy) void(^resized)(void);
@end
@implementation WorkspaceBody
- (void)resizeSubviewsWithOldSize:(NSSize)old{if(self.resized)self.resized();else[super resizeSubviewsWithOldSize:old];}
@end
@interface WorkspaceDivider:NSView
@property(nonatomic,copy) void(^moved)(CGFloat);
@property(nonatomic,copy) void(^finished)(void);
@end
@implementation WorkspaceDivider{
    CGFloat _grab;
}
- (void)resetCursorRects{[self addCursorRect:self.bounds cursor:NSCursor.resizeLeftRightCursor];}
- (void)drawRect:(NSRect)dirty{(void)dirty;NSRect b=self.bounds;[rgb(61,70,78)setFill];[[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(NSMidX(b)-1,8,2,MAX(1,NSHeight(b)-16)) xRadius:1 yRadius:1]fill];[rgb(118,138,150)setFill];[[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(NSMidX(b)-1.5,NSMidY(b)-23,3,46) xRadius:1.5 yRadius:1.5]fill];}
- (BOOL)acceptsFirstMouse:(NSEvent*)e{(void)e;return YES;}
- (void)mouseDown:(NSEvent*)e{_grab=[self convertPoint:e.locationInWindow fromView:nil].x;}
- (void)mouseDragged:(NSEvent*)e{if(self.moved)self.moved([self.superview convertPoint:e.locationInWindow fromView:nil].x-_grab);}
- (void)mouseUp:(NSEvent*)e{(void)e;if(self.finished)self.finished();}
@end

@interface Studio:NSObject<NSApplicationDelegate,NSTableViewDataSource,NSTableViewDelegate,NSWindowDelegate>{
    Midi original,working;BOOL loaded,busy,sequenceValid,notationDirty,chartDirty,transcribing,scoreReadable;std::vector<size_t> visibleTracks;double cursor;NSInteger lastSelectedTrack;
    Part scorePart;std::vector<ChartBar> leadBars;NSInteger viewMode,scoreTrack,scoreStaffMode,scoreSnap,chartDensity;NSUInteger projectGeneration;
    std::vector<Midi> editUndo;
    std::vector<std::map<size_t,ciapo::region::AudioRegions>> audioUndo;
    std::vector<ciapo::sync::Anchor> tempoAnchors;
    std::set<size_t> arrangementSelected;BOOL settingTrackSelection;
    ciapo::region::MidiSlice midiClipboard;ciapo::region::AudioRegions audioClipboard;NSInteger clipboardKind,clipboardTrack;double audioClipboardLength;
    std::vector<Note> pianoClipboard;int pianoClipboardPPQ;
    BOOL transportRunning,recording,bounceTap;double playStarted,playStartSeconds,recordOffset,recordStarted,bounceOldCursor;
}
@property(nonatomic,strong) NSWindow *window;
@property(nonatomic,strong) NSImageView *brandLogo;
@property(nonatomic,strong) WorkspaceBody *workspaceSplit;
@property(nonatomic,strong) WorkspaceDivider *leftDivider,*rightDivider;
@property(nonatomic,strong) AVAudioEngine *engine;
@property(nonatomic,strong) AVAudioSequencer *sequence;
@property(nonatomic,strong) NSMutableDictionary<NSNumber*,ChannelStrip*> *strips;
@property(nonatomic,strong) NSMutableDictionary<NSString*,NSWindow*> *pluginWindows;
@property(nonatomic,strong) NSMutableDictionary<NSString*,id> *factories;
@property(nonatomic,strong) NSMutableArray<NSValue*> *instruments,*effects;
@property(nonatomic,strong) NSMutableArray<NSString*> *instrumentNames,*effectNames;
@property(nonatomic,strong) NSPopUpButton *instrumentMenu,*effectMenu,*channelMenu,*exportMenu;
@property(nonatomic,strong) NSTableView *table;
@property(nonatomic,strong) NSScrollView *trackScroll;
@property(nonatomic) BOOL syncingTrackScroll;
@property(nonatomic,strong) NSButton *playButton,*instrumentButton,*effectButton,*mute,*solo,*eqOn,*compOn,*insertOn,*protect,*applyAll,*applyTrack,*resetButton;
@property(nonatomic,strong) NSSlider *master,*trackGain,*pan,*low,*mid,*high,*threshold,*headroom,*makeup,*attack,*releaseSlider,*timing,*velocity,*duration;
@property(nonatomic,strong) NSMutableDictionary<NSNumber*,NSTextField*> *values;
@property(nonatomic,strong) NSTextField *status,*fileName,*counter,*trackTitle,*inspectorTitle;
@property(nonatomic,strong) NSView *mixPanel,*humanPanel;
@property(nonatomic,strong) Canvas *canvas,*mainCanvas,*editorCanvas;
@property(nonatomic,strong) NSPanel *editorWindow,*mixerWindow;
@property(nonatomic,strong) NSTextField *editorRangeLabel,*mainEditHint;
@property(nonatomic,strong) NSScrollView *mixerScroll;
@property(nonatomic,strong) NSMutableDictionary<NSNumber*,NSView*> *mixerCards;
@property(nonatomic,copy) NSString *mixerSignature;
@property(nonatomic,strong) NSMutableDictionary<NSNumber*,NSString*> *trackIcons;
@property(nonatomic,strong) NSScrollView *canvasScroll;
@property(nonatomic,strong) NSView *regionTools;
@property(nonatomic,strong) NSTextField *rangeLabel;
@property(nonatomic,strong) NSSegmentedControl *toolControl;
@property(nonatomic,strong) NSSegmentedControl *editorToolControl;
@property(nonatomic,strong) NSPopUpButton *mainGridMenu,*editorGridMenu;
@property(nonatomic,strong) NSButton *mainQuantizeButton,*mainVelocityButton,*editorQuantizeButton,*editorVelocityButton;
@property(nonatomic) double pianoGridStep;
@property(nonatomic,strong) AVAudioUnit *previewInstrument;
@property(nonatomic) int previewPitch,previewChannel;
@property(nonatomic,strong) NotationView *notation;
@property(nonatomic,strong) NSView *scoreTools,*leadTools;
@property(nonatomic,strong) NSPopUpButton *staffMenu,*rhythmMenu,*chordDensityMenu;
@property(nonatomic,strong) NSTextField *scorePageLabel,*leadPageLabel;
@property(nonatomic,strong) NSButton *voiceButton,*readableScoreButton;
@property(nonatomic,strong) NSMutableDictionary<NSNumber*,NSString*> *chordEdits,*lyrics;
@property(nonatomic,strong) NSURLSession *transcriptionSession;
@property(nonatomic,strong) SFSpeechRecognizer *speechRecognizer;
@property(nonatomic,strong) SFSpeechRecognitionTask *speechTask;
@property(nonatomic,strong) AVAudioFile *voiceSource;
@property(nonatomic,strong) NSURL *voiceChunkURL;
@property(nonatomic,strong) NSMutableArray<NSDictionary*> *voiceParts;
@property(nonatomic,strong) NSMutableArray<NSString*> *voicePlain;
@property(nonatomic) int64_t voiceNextFrame;
@property(nonatomic) NSUInteger voiceRun,voiceChunk,voiceChunkCount,voiceSkipped;
@property(nonatomic) BOOL voiceOnDevice;
@property(nonatomic,strong) NSTimer *timer;
@property(nonatomic,strong) NSURL *sourceURL,*projectURL;
@property(nonatomic,strong) NSSegmentedControl *modeControl;
@property(nonatomic,strong) NSMutableArray<NSDictionary*>*restoreJobs;
@property(nonatomic,strong) NSMutableArray<NSString*>*restoreWarnings;
@property(nonatomic,strong) NSMutableArray<NSDictionary*>*undoChords,*undoMedia,*undoLyrics;
@property(nonatomic,strong) id eventMonitor;
@property(nonatomic,strong) NSMutableDictionary<NSNumber*,AudioClip*>*clips;
@property(nonatomic,strong) AVAudioRecorder*recorder;
@property(nonatomic,strong) MixCapture*capture;
@property(nonatomic,strong) OfflineBounce*offlineBounce;
@property(nonatomic,strong) OfflineStemBatch*stemBatch;
@property(nonatomic,strong) NSTextField*bounceTitle;
@property(nonatomic,strong) NSPanel*bouncePanel;
@property(nonatomic,strong) NSProgressIndicator*bounceProgress;
@property(nonatomic,strong) NSURL*bounceDestination;
@property(nonatomic,strong) NSButton *recordButton,*audioPositionButton,*tempo,*clickButton;
@property(nonatomic,strong) AVAudioPlayerNode*clickPlayer;
@property(nonatomic) BOOL clickEnabled;
@end

@implementation Studio
- (void)applicationDidFinishLaunching:(NSNotification*)n{
    (void)n;lastSelectedTrack=-1;self.pianoGridStep=.25;scoreTrack=-1;scoreSnap=2;chartDensity=2;scoreReadable=YES;notationDirty=YES;chartDirty=YES;self.clips=[NSMutableDictionary dictionary];self.undoChords=[NSMutableArray array];self.undoMedia=[NSMutableArray array];self.undoLyrics=[NSMutableArray array];self.trackIcons=[NSMutableDictionary dictionary];self.chordEdits=[NSMutableDictionary dictionary];self.lyrics=[NSMutableDictionary dictionary];self.engine=[AVAudioEngine new];self.strips=[NSMutableDictionary dictionary];self.pluginWindows=[NSMutableDictionary dictionary];self.factories=[NSMutableDictionary dictionary];self.values=[NSMutableDictionary dictionary];self.instruments=[NSMutableArray array];self.effects=[NSMutableArray array];self.instrumentNames=[NSMutableArray array];self.effectNames=[NSMutableArray array];
    self.window=[[NSWindow alloc]initWithContentRect:NSMakeRect(100,100,1370,810) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable|NSWindowStyleMaskResizable backing:NSBackingStoreBuffered defer:NO];self.window.releasedWhenClosed=NO;self.window.title=@"Ciapò Studio 0.9.10";self.window.minSize=NSMakeSize(1250,680);self.window.delegate=self;self.window.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    NSView *root=self.window.contentView;root.wantsLayer=YES;root.layer.backgroundColor=rgb(19,23,29).CGColor;CGFloat W=root.bounds.size.width,H=root.bounds.size.height;
    NSView *bar=box(NSMakeRect(15,H-119,W-30,104),panel());bar.autoresizingMask=NSViewWidthSizable|NSViewMinYMargin;[root addSubview:bar];
    [bar addSubview:label(@"Ciapò Studio",NSMakeRect(14,66,235,27),23,ink(),NSFontWeightSemibold)];self.fileName=label(@"Nessun brano",NSMakeRect(16,44,240,20),12,dim());[bar addSubview:self.fileName];
    [bar addSubview:btn(@"Apri MIDI…",NSMakeRect(12,8,105,30),self,@selector(openMidi:))];[bar addSubview:btn(@"+ Aggiungi",NSMakeRect(115,8,102,30),self,@selector(addMidi:))];
    self.exportMenu=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(220,8,130,30) pullsDown:YES];[self.exportMenu addItemsWithTitles:@[@"Esporta brano…",@"Audio / MIDI…",@"MIDI: tutte le tracce",@"MIDI: selezionata"]];self.exportMenu.target=self;self.exportMenu.action=@selector(exportChoice:);[bar addSubview:self.exportMenu];[bar addSubview:btn(@"Salva progetto",NSMakeRect(243,68,108,27),self,@selector(saveProject:))];
    CGFloat tx=362;[bar addSubview:btn(@"|◀",NSMakeRect(tx,61,44,32),self,@selector(toStart:))];[bar addSubview:btn(@"◀◀",NSMakeRect(tx+46,61,49,32),self,@selector(back:))];
    self.playButton=btn(@"▶ Riproduci",NSMakeRect(tx+97,61,113,32),self,@selector(toggle:));[bar addSubview:self.playButton];[bar addSubview:btn(@"■ Stop",NSMakeRect(tx+212,61,66,32),self,@selector(stop:))];[bar addSubview:btn(@"▶▶",NSMakeRect(tx+280,61,46,32),self,@selector(forward:))];
    self.recordButton=btn(@"● REC",NSMakeRect(tx+328,61,68,32),self,@selector(recordVoice:));self.recordButton.contentTintColor=rgb(237,114,110);[bar addSubview:self.recordButton];
    self.counter=label(@"00:00 · 1.0 beat",NSMakeRect(tx+5,23,263,29),20,accent(),NSFontWeightMedium);self.counter.font=[NSFont monospacedDigitSystemFontOfSize:20 weight:NSFontWeightMedium];[bar addSubview:self.counter];
    self.tempo=btn(@"120 BPM ▾",NSMakeRect(tx+276,25,130,28),self,@selector(tempoDialog:));[bar addSubview:self.tempo];self.clickButton=btn(@"Metronomo",NSMakeRect(tx+276,2,130,22),self,@selector(toggleClick:));[self.clickButton setButtonType:NSButtonTypePushOnPushOff];[bar addSubview:self.clickButton];
    [bar addSubview:label(@"MASTER",NSMakeRect(tx+410,65,112,23),11,dim(),NSFontWeightSemibold)];self.master=[NSSlider sliderWithValue:.68 minValue:0 maxValue:1 target:self action:@selector(masterChanged:)];self.master.frame=NSMakeRect(tx+408,39,170,24);self.master.continuous=YES;[bar addSubview:self.master];
    [bar addSubview:btn(@"+ Audio…",NSMakeRect(944,65,86,29),self,@selector(importAudio:))];[bar addSubview:btn(@"Mixer",NSMakeRect(1031,65,84,29),self,@selector(toggleMixer:))];[bar addSubview:btn(@"Esporta…",NSMakeRect(944,31,86,29),self,@selector(exportMix:))];self.audioPositionButton=btn(@"Posizione…",NSMakeRect(1031,31,84,29),self,@selector(audioOffset:));[bar addSubview:self.audioPositionButton];
    [bar addSubview:label(@"Tab / Spazio: play-pausa   ·   ← →: spostamento",NSMakeRect(tx+410,8,340,19),11,dim())];
    // Reserved top-right brand area. Keep controls clear even at minimum window width.
    NSURL*brandURL=[NSBundle.mainBundle URLForResource:@"CiapoLogo" withExtension:@"jpg"];
    if(brandURL){
        self.brandLogo=[[NSImageView alloc]initWithFrame:NSMakeRect(NSWidth(bar.bounds)-102,9,92,86)];
        self.brandLogo.image=[[NSImage alloc]initWithContentsOfURL:brandURL];
        self.brandLogo.imageScaling=NSImageScaleProportionallyUpOrDown;self.brandLogo.imageAlignment=NSImageAlignCenter;
        self.brandLogo.autoresizingMask=NSViewMinXMargin;self.brandLogo.toolTip=@"Ciapò Studio";self.brandLogo.identifier=@"ciapoBrandLogo";
        [bar addSubview:self.brandLogo];
    }
    CGFloat leftW=242,rightW=318,bodyH=H-177;
    NSView *left=box(NSMakeRect(15,48,leftW,bodyH),panel());left.autoresizingMask=NSViewHeightSizable;[root addSubview:left];
    NSTextField *lt=label(@"Tracce",NSMakeRect(15,bodyH-39,205,27),17,ink(),NSFontWeightSemibold);lt.autoresizingMask=NSViewMinYMargin;[left addSubview:lt];
    NSScrollView *list=[[NSScrollView alloc]initWithFrame:NSMakeRect(8,27,leftW-16,bodyH-166)];list.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;list.hasVerticalScroller=YES;list.autohidesScrollers=YES;list.drawsBackground=NO;self.trackScroll=list;
    self.table=[[TrackTable alloc]initWithFrame:list.bounds];self.table.rowHeight=108;self.table.allowsMultipleSelection=YES;self.table.intercellSpacing=NSMakeSize(0,0);self.table.backgroundColor=panel();self.table.headerView=nil;self.table.delegate=self;self.table.dataSource=self;self.table.target=self;self.table.doubleAction=@selector(openTrackEditor:);[self.table registerForDraggedTypes:@[@"it.ciapo.track-index"]];[self.table setDraggingSourceOperationMask:NSDragOperationMove forLocal:YES];self.table.usesAlternatingRowBackgroundColors=NO;NSTableColumn *col=[[NSTableColumn alloc]initWithIdentifier:@"track"];col.width=leftW-21;col.minWidth=215;col.resizingMask=NSTableColumnAutoresizingMask;[self.table addTableColumn:col];self.table.columnAutoresizingStyle=NSTableViewLastColumnOnlyAutoresizingStyle;list.documentView=self.table;[left addSubview:list];
    NSView *center=box(NSMakeRect(leftW+25,48,W-leftW-rightW-50,bodyH),panel());center.autoresizingMask=NSViewHeightSizable|NSViewWidthSizable;[root addSubview:center];
    self.trackTitle=label(@"Arrangiamento",NSMakeRect(13,bodyH-41,center.bounds.size.width-345,28),16,ink(),NSFontWeightSemibold);self.trackTitle.autoresizingMask=NSViewWidthSizable|NSViewMinYMargin;[center addSubview:self.trackTitle];
    NSSegmentedControl *mode=[NSSegmentedControl segmentedControlWithLabels:@[@"Arrangia",@"Piano roll",@"Score",@"Accordi + testo"] trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(canvasMode:)];mode.frame=NSMakeRect(center.bounds.size.width-331,bodyH-39,320,27);mode.selectedSegment=0;mode.autoresizingMask=NSViewMinXMargin|NSViewMinYMargin;[center addSubview:mode];self.modeControl=mode;
    self.canvasScroll=[[NSScrollView alloc]initWithFrame:NSMakeRect(10,11,center.bounds.size.width-20,bodyH-118)];self.canvasScroll.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;self.canvasScroll.hasVerticalScroller=YES;self.canvasScroll.autohidesScrollers=YES;self.canvasScroll.drawsBackground=NO;[center addSubview:self.canvasScroll];
    self.canvas=[[Canvas alloc]initWithFrame:self.canvasScroll.bounds];self.canvas.track=-1;self.canvas.overview=YES;__weak Studio *ws=self;self.canvas.seek=^(double b){[ws seek:b resume:YES];};self.canvas.selectTrack=^(NSInteger idx){if(ws.editorWindow)[ws closeRegionEditor:nil];[ws selectTrackIndex:idx];};self.canvas.rangeChanged=^{[ws updateRangeLabel];};self.canvas.splitAt=^(double b){[ws splitAtBeat:b];};self.canvas.regionMenu=^NSMenu*(NSInteger idx){return [ws contextMenuForTrack:idx includeRegions:YES];};
    self.canvas.dropFiles=^(NSArray<NSURL*>*urls,double beat,NSInteger track){[ws importDroppedAudio:urls beat:beat track:track];};
    self.canvas.moveAudioRegion=^(NSInteger from,NSInteger to,double a,double b,double dest){[ws moveDraggedAudioFrom:from to:to start:a end:b destination:dest];};((TrackTable*)self.table).trackMenu=^NSMenu*(NSInteger row){Studio*strong=ws;if(!strong||row<0||row>=(NSInteger)strong->visibleTracks.size())return [strong contextMenuForTrack:-1 includeRegions:NO];NSInteger idx=strong->visibleTracks[row];[strong selectTrackIndex:idx];return [strong contextMenuForTrack:idx includeRegions:NO];};self.canvas.openRegionEditor=^(NSInteger idx,double a,double b){[ws showRegionEditor:idx start:a end:b];};self.canvasScroll.documentView=self.canvas;self.mainCanvas=self.canvas;self.canvas.trackOrder=&visibleTracks;self.canvas.arrangementSelection=&arrangementSelected;self.canvas.selectTracks=^(const std::set<size_t>&ids,NSInteger primary){[ws applyTrackSelection:ids primary:primary scroll:NO];};((TrackTable*)self.table).trackToggle=^(NSInteger row){[ws toggleTrackRow:row];};self.canvas.trackIcons=self.trackIcons;[self wirePianoCanvas:self.canvas];
    self.mainCanvas.rowHeightChanged=^(NSInteger idx){[ws refreshTrackHeight:idx];};
    for(NSScrollView*scroll in @[self.trackScroll,self.canvasScroll]){scroll.contentView.postsBoundsChangedNotifications=YES;[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(trackScrollChanged:) name:NSViewBoundsDidChangeNotification object:scroll.contentView];}
    self.notation=[[NotationView alloc]initWithFrame:NSMakeRect(10,11,center.bounds.size.width-20,bodyH-118)];self.notation.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;self.notation.hidden=YES;self.notation.seek=^(double b){[ws seek:b resume:YES];};self.notation.editBar=^(NSInteger idx){[ws editChordBar:idx];};self.notation.selectedPitch=-1;self.notation.editNote=^(Unit tick,int pitch,BOOL add){[ws editScoreAt:tick pitch:pitch add:add];};[center addSubview:self.notation];
    CGFloat toolW=center.bounds.size.width-20;
    self.regionTools=[[NSView alloc]initWithFrame:NSMakeRect(10,bodyH-105,toolW,61)];self.regionTools.autoresizingMask=NSViewWidthSizable|NSViewMinYMargin;[center addSubview:self.regionTools];
    self.toolControl=[NSSegmentedControl segmentedControlWithLabels:@[@"Seleziona",@"Matita",@"Forbici"] trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(selectRegionTool:)];self.toolControl.frame=NSMakeRect(0,32,189,27);self.toolControl.selectedSegment=0;[self.regionTools addSubview:self.toolControl];
    [self.regionTools addSubview:btn(@"Split",NSMakeRect(192,32,51,27),self,@selector(splitRegion:))];[self.regionTools addSubview:btn(@"Taglia",NSMakeRect(244,32,56,27),self,@selector(cutRegion:))];[self.regionTools addSubview:btn(@"Copia",NSMakeRect(301,32,55,27),self,@selector(copyRegion:))];[self.regionTools addSubview:btn(@"Incolla",NSMakeRect(357,32,61,27),self,@selector(pasteRegion:))];[self.regionTools addSubview:btn(@"Duplica",NSMakeRect(419,32,64,27),self,@selector(duplicateRegion:))];[self.regionTools addSubview:btn(@"Elimina",NSMakeRect(484,32,64,27),self,@selector(deleteRegion:))];
    [self.regionTools addSubview:btn(@"−",NSMakeRect(0,1,34,27),self,@selector(zoomOut:))];[self.regionTools addSubview:btn(@"+",NSMakeRect(35,1,34,27),self,@selector(zoomIn:))];[self.regionTools addSubview:btn(@"Adatta",NSMakeRect(70,1,66,27),self,@selector(zoomFit:))];[self.regionTools addSubview:btn(@"↕ +",NSMakeRect(139,1,47,27),self,@selector(zoomRowUp:))];[self.regionTools addSubview:btn(@"↕ −",NSMakeRect(187,1,47,27),self,@selector(zoomRowDown:))];self.mainGridMenu=[self pianoGridMenuAt:NSMakeRect(239,1,116,27)];self.mainGridMenu.hidden=YES;[self.regionTools addSubview:self.mainGridMenu];self.rangeLabel=label(@"Trascina per selezionare",NSMakeRect(360,5,toolW-360,20),11,dim());self.rangeLabel.autoresizingMask=NSViewWidthSizable;[self.regionTools addSubview:self.rangeLabel];self.mainQuantizeButton=btn(@"Quantizza…",NSMakeRect(360,1,100,27),self,@selector(pianoQuantizeDialog:));self.mainQuantizeButton.hidden=YES;[self.regionTools addSubview:self.mainQuantizeButton];self.mainVelocityButton=btn(@"Velocity…",NSMakeRect(461,1,89,27),self,@selector(pianoVelocityDialog:));self.mainVelocityButton.hidden=YES;[self.regionTools addSubview:self.mainVelocityButton];self.mainEditHint=label(@"Doppio clic sulla regione per aprire l’editor",NSMakeRect(4,34,490,24),13,accent(),NSFontWeightMedium);[self.regionTools addSubview:self.mainEditHint];[self updateMainEditTools];
    self.scoreTools=[[NSView alloc]initWithFrame:NSMakeRect(10,bodyH-105,toolW,61)];self.scoreTools.autoresizingMask=NSViewWidthSizable|NSViewMinYMargin;self.scoreTools.hidden=YES;[center addSubview:self.scoreTools];
    self.staffMenu=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(0,32,142,27)pullsDown:NO];[self.staffMenu addItemsWithTitles:@[@"Pentagramma auto",@"Pianoforte · doppio",@"Chiave di violino",@"Chiave di basso"]];self.staffMenu.target=self;self.staffMenu.action=@selector(scoreSetting:);[self.scoreTools addSubview:self.staffMenu];
    self.rhythmMenu=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(144,32,119,27)pullsDown:NO];[self.rhythmMenu addItemsWithTitles:@[@"Griglia 1/8",@"Griglia 1/16",@"Griglia 1/32"]];[self.rhythmMenu selectItemAtIndex:1];self.rhythmMenu.target=self;self.rhythmMenu.action=@selector(scoreSetting:);[self.scoreTools addSubview:self.rhythmMenu];
    [self.scoreTools addSubview:btn(@"◀",NSMakeRect(270,32,42,27),self,@selector(previousPage:))];[self.scoreTools addSubview:btn(@"▶",NSMakeRect(314,32,42,27),self,@selector(nextPage:))];self.scorePageLabel=label(@"1 / 1",NSMakeRect(363,36,95,20),12,ink(),NSFontWeightMedium);[self.scoreTools addSubview:self.scorePageLabel];self.readableScoreButton=[NSButton checkboxWithTitle:@"Ritmo leggibile" target:self action:@selector(scoreSetting:)];self.readableScoreButton.frame=NSMakeRect(457,34,132,23);self.readableScoreButton.state=NSControlStateValueOn;[self.scoreTools addSubview:self.readableScoreButton];
    [self.scoreTools addSubview:btn(@"PDF partitura…",NSMakeRect(0,1,132,27),self,@selector(exportNotationPDF:))];[self.scoreTools addSubview:btn(@"MusicXML…",NSMakeRect(134,1,116,27),self,@selector(exportMusicXML:))];[self.scoreTools addSubview:btn(@"＋ Nota",NSMakeRect(251,1,80,27),self,@selector(addScoreNote:))];[self.scoreTools addSubview:btn(@"Trasponi…",NSMakeRect(332,1,100,27),self,@selector(transposeDialog:))];
    self.leadTools=[[NSView alloc]initWithFrame:self.scoreTools.frame];self.leadTools.autoresizingMask=NSViewWidthSizable|NSViewMinYMargin;self.leadTools.hidden=YES;[center addSubview:self.leadTools];
    self.chordDensityMenu=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(0,32,130,27)pullsDown:NO];[self.chordDensityMenu addItemsWithTitles:@[@"1 analisi / battuta",@"2 analisi / battuta",@"4 analisi / battuta"]];[self.chordDensityMenu selectItemAtIndex:1];self.chordDensityMenu.target=self;self.chordDensityMenu.action=@selector(densityChanged:);[self.leadTools addSubview:self.chordDensityMenu];
    [self.leadTools addSubview:btn(@"Rileva accordi",NSMakeRect(132,32,126,27),self,@selector(analyzeChords:))];[self.leadTools addSubview:btn(@"◀",NSMakeRect(260,32,42,27),self,@selector(previousPage:))];[self.leadTools addSubview:btn(@"▶",NSMakeRect(303,32,42,27),self,@selector(nextPage:))];self.leadPageLabel=label(@"1 / 1",NSMakeRect(350,36,82,20),12,ink(),NSFontWeightMedium);[self.leadTools addSubview:self.leadPageLabel];
    [self.leadTools addSubview:btn(@"Testo…",NSMakeRect(0,0,85,27),self,@selector(editLyrics:))];self.voiceButton=btn(@"Riconosci voce…",NSMakeRect(87,0,110,27),self,@selector(transcribeVoice:));[self.leadTools addSubview:self.voiceButton];[self.leadTools addSubview:btn(@"PDF leggio…",NSMakeRect(199,0,112,27),self,@selector(exportNotationPDF:))];[self.leadTools addSubview:btn(@"Testo con tempi…",NSMakeRect(312,0,130,27),self,@selector(importTimedLyrics:))];
    NSView *right=box(NSMakeRect(W-rightW-15,48,rightW,bodyH),panel());right.autoresizingMask=NSViewMinXMargin|NSViewHeightSizable;[root addSubview:right];
    self.inspectorTitle=label(@"Canale selezionato",NSMakeRect(13,bodyH-38,rightW-25,25),16,ink(),NSFontWeightSemibold);self.inspectorTitle.autoresizingMask=NSViewWidthSizable|NSViewMinYMargin;[right addSubview:self.inspectorTitle];
    NSSegmentedControl *tabs=[NSSegmentedControl segmentedControlWithLabels:@[@"Strumento / MIDI",@"Humanize"] trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(inspectorMode:)];tabs.frame=NSMakeRect(12,bodyH-72,rightW-24,29);tabs.selectedSegment=0;tabs.autoresizingMask=NSViewWidthSizable|NSViewMinYMargin;[right addSubview:tabs];
    NSScrollView *mixScroll=[[NSScrollView alloc]initWithFrame:NSMakeRect(9,8,rightW-18,bodyH-88)];mixScroll.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;mixScroll.hasVerticalScroller=YES;mixScroll.drawsBackground=NO;[right addSubview:mixScroll];self.mixPanel=mixScroll;
    NSView *mix=[[NSView alloc]initWithFrame:NSMakeRect(0,0,rightW-31,781)];mixScroll.documentView=mix;CGFloat y=754,ww=mix.bounds.size.width;
    [mix addSubview:label(@"STRUMENTO",NSMakeRect(5,y,205,18),10,dim(),NSFontWeightSemibold)];self.instrumentMenu=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(3,y-29,ww-8,28) pullsDown:NO];self.instrumentMenu.target=self;self.instrumentMenu.action=@selector(selectInstrument:);[mix addSubview:self.instrumentMenu];self.instrumentButton=btn(@"Apri strumento",NSMakeRect(3,y-60,ww/2-5,28),self,@selector(openInstrument:));[mix addSubview:self.instrumentButton];[mix addSubview:btn(@"Riscansiona AU",NSMakeRect(ww/2,y-60,ww/2-4,28),self,@selector(scan:))];y-=91;
    [mix addSubview:label(@"MIDI",NSMakeRect(5,y,56,20),11,dim(),NSFontWeightSemibold)];self.channelMenu=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(55,y-5,ww-60,28) pullsDown:NO];[self.channelMenu addItemWithTitle:@"Canale originale"];for(int i=1;i<=16;i++)[self.channelMenu addItemWithTitle:[NSString stringWithFormat:@"Canale %d",i]];self.channelMenu.target=self;self.channelMenu.action=@selector(channelChanged:);[mix addSubview:self.channelMenu];y-=35;
    self.mute=[NSButton checkboxWithTitle:@"Mute" target:self action:@selector(mixToggle:)];self.mute.frame=NSMakeRect(6,y,90,25);self.mute.tag=1;[mix addSubview:self.mute];self.solo=[NSButton checkboxWithTitle:@"Solo" target:self action:@selector(mixToggle:)];self.solo.frame=NSMakeRect(100,y,90,25);self.solo.tag=2;[mix addSubview:self.solo];y-=41;
    self.trackGain=[self slider:mix title:@"Volume" y:y min:-60 max:6 value:-3 tag:1];y-=48;self.pan=[self slider:mix title:@"Pan" y:y min:-1 max:1 value:0 tag:2];y-=43;
    self.insertOn=[NSButton checkboxWithTitle:@"INSERT EFFETTO AU" target:self action:@selector(mixToggle:)];self.insertOn.tag=5;self.insertOn.frame=NSMakeRect(4,y,ww-9,24);[mix addSubview:self.insertOn];self.effectMenu=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(3,y-30,ww-8,28) pullsDown:NO];self.effectMenu.target=self;self.effectMenu.action=@selector(selectEffect:);[mix addSubview:self.effectMenu];self.effectButton=btn(@"Apri effetto",NSMakeRect(3,y-61,ww-8,28),self,@selector(openEffect:));[mix addSubview:self.effectButton];y-=101;
    self.eqOn=[NSButton checkboxWithTitle:@"EQUALIZZATORE · 3 BANDE" target:self action:@selector(mixToggle:)];self.eqOn.tag=3;self.eqOn.frame=NSMakeRect(4,y,ww-10,23);[mix addSubview:self.eqOn];y-=29;
    self.low=[self slider:mix title:@"Bassi · 110 Hz" y:y min:-12 max:12 value:0 tag:3];y-=43;self.mid=[self slider:mix title:@"Medi · 1 kHz" y:y min:-12 max:12 value:0 tag:4];y-=43;self.high=[self slider:mix title:@"Alti · 8 kHz" y:y min:-12 max:12 value:0 tag:5];y-=49;
    self.compOn=[NSButton checkboxWithTitle:@"COMPRESSORE" target:self action:@selector(mixToggle:)];self.compOn.tag=4;self.compOn.frame=NSMakeRect(4,y,ww-10,23);[mix addSubview:self.compOn];y-=29;
    self.threshold=[self slider:mix title:@"Soglia" y:y min:-50 max:0 value:-18 tag:6];y-=43;self.headroom=[self slider:mix title:@"Headroom" y:y min:.1 max:30 value:5 tag:7];y-=43;self.makeup=[self slider:mix title:@"Make-up" y:y min:-12 max:20 value:0 tag:8];y-=43;self.attack=[self slider:mix title:@"Attacco" y:y min:.001 max:.15 value:.01 tag:9];y-=43;self.releaseSlider=[self slider:mix title:@"Rilascio" y:y min:.02 max:1 value:.15 tag:10];
    // Ensure the bottom of the inspector is reachable even on smaller displays.
    CGFloat shift=std::max<CGFloat>(0,44-y);if(shift>0){for(NSView*v in mix.subviews){NSRect f=v.frame;f.origin.y+=shift;v.frame=f;}NSRect f=mix.frame;f.size.height+=shift;mix.frame=f;}
    [mixScroll.contentView scrollToPoint:NSMakePoint(0,std::max(0.,mix.frame.size.height-mixScroll.contentSize.height))];[mixScroll reflectScrolledClipView:mixScroll.contentView];
    NSScrollView *humScroll=[[NSScrollView alloc]initWithFrame:mixScroll.frame];humScroll.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;humScroll.hasVerticalScroller=YES;humScroll.drawsBackground=NO;humScroll.hidden=YES;[right addSubview:humScroll];self.humanPanel=humScroll;
    NSView *hum=[[NSView alloc]initWithFrame:NSMakeRect(0,0,ww,425)];humScroll.documentView=hum;CGFloat hy=393;
    [hum addSubview:label(@"Interpretazione MIDI",NSMakeRect(5,hy,ww-10,24),17,ink(),NSFontWeightSemibold)];hy-=39;
    self.timing=[self slider:hum title:@"Timing" y:hy min:0 max:35 value:10 tag:11];hy-=59;self.velocity=[self slider:hum title:@"Dinamica" y:hy min:0 max:20 value:5 tag:12];hy-=59;self.duration=[self slider:hum title:@"Durata" y:hy min:0 max:20 value:4 tag:13];hy-=57;
    self.protect=[NSButton checkboxWithTitle:@"Proteggi note basse (< C2)" target:nil action:NULL];self.protect.frame=NSMakeRect(5,hy,ww-8,24);self.protect.state=NSControlStateValueOn;[hum addSubview:self.protect];hy-=34;
    for(int i=0;i<3;i++){NSButton *b=btn(@[@"Piano",@"Archi",@"Preciso"][i],NSMakeRect(3+i*(ww/3),hy,ww/3-3,28),self,@selector(preset:));b.tag=i;[hum addSubview:b];}hy-=37;
    self.applyAll=btn(@"Applica a tutte le tracce",NSMakeRect(4,hy,ww-9,30),self,@selector(humanize:));[hum addSubview:self.applyAll];hy-=33;self.applyTrack=btn(@"Applica alla traccia selezionata",NSMakeRect(4,hy,ww-9,30),self,@selector(humanize:));self.applyTrack.tag=1;[hum addSubview:self.applyTrack];self.resetButton=btn(@"Ripristina note originali",NSMakeRect(4,hy-34,ww-9,30),self,@selector(resetMidi:));[hum addSubview:self.resetButton];
    for(NSView*document in @[mix,hum]){
        CGFloat dw=document.bounds.size.width;
        for(NSView*v in document.subviews){
            NSRect f=v.frame;
            if(v.autoresizingMask!=NSViewNotSizable)continue;
            if(f.origin.x>=dw*.45&&f.size.width<dw*.4)v.autoresizingMask=NSViewMinXMargin;
            else if(f.size.width>=dw*.55||v==self.channelMenu)v.autoresizingMask=NSViewWidthSizable;
            else if([v isKindOfClass:[NSButton class]]&&f.size.width>=dw*.29&&f.origin.x>2)v.autoresizingMask=NSViewWidthSizable|NSViewMinXMargin|NSViewMaxXMargin;
        }
        document.autoresizingMask=NSViewWidthSizable;
    }
    WorkspaceBody*split=[[WorkspaceBody alloc]initWithFrame:NSMakeRect(15,48,W-30,bodyH)];split.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;
    CGFloat d=10;
    [left removeFromSuperview];[center removeFromSuperview];[right removeFromSuperview];
    left.frame=NSMakeRect(0,0,leftW,bodyH);center.frame=NSMakeRect(leftW+d,0,W-30-leftW-rightW-2*d,bodyH);right.frame=NSMakeRect(W-30-rightW,0,rightW,bodyH);
    [split addSubview:left];[split addSubview:center];[split addSubview:right];self.workspaceSplit=split;
    self.leftDivider=[[WorkspaceDivider alloc]initWithFrame:NSZeroRect];self.rightDivider=[[WorkspaceDivider alloc]initWithFrame:NSZeroRect];
    [split addSubview:self.leftDivider];[split addSubview:self.rightDivider];
    self.leftDivider.moved=^(CGFloat x){[ws moveWorkspaceDivider:0 to:x];};self.rightDivider.moved=^(CGFloat x){[ws moveWorkspaceDivider:1 to:x];};
    self.leftDivider.finished=^{[ws rememberWorkspaceWidths];};self.rightDivider.finished=^{[ws rememberWorkspaceWidths];};
    split.resized=^{Studio*active=ws;if(active)[active layoutWorkspaceLeft:NSWidth(active.workspaceSplit.subviews[0].frame) right:NSWidth(active.workspaceSplit.subviews[2].frame)];};
    [root addSubview:split];NSUserDefaults*settings=NSUserDefaults.standardUserDefaults;CGFloat lw=[settings doubleForKey:@"CiapoLeftPaneWidth"],rw=[settings doubleForKey:@"CiapoRightPaneWidth"];[self layoutWorkspaceLeft:lw>0?lw:242 right:rw>0?rw:318];
    self.status=label(@"Pronto · Apri uno o più file MIDI",NSMakeRect(18,9,W-35,27),12,dim());self.status.autoresizingMask=NSViewWidthSizable;[root addSubview:self.status];
    [self configureMenu];[self.window center];[self.window makeKeyAndOrderFront:nil];[NSApp activateIgnoringOtherApps:YES];[self scan:nil];[self syncInspector];[self updateValueLabels];
    self.eventMonitor=[NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown handler:^NSEvent*(NSEvent*e){return [ws keyEvent:e];}];
    self.timer=[NSTimer scheduledTimerWithTimeInterval:.06 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
}
// Keep all three workspace panes usable while letting either divider move freely.
- (void)layoutWorkspaceLeft:(CGFloat)left right:(CGFloat)right{
    WorkspaceBody*split=self.workspaceSplit;if(split.subviews.count<5)return;
    const CGFloat d=10;CGFloat H=NSHeight(split.bounds),available=NSWidth(split.bounds)-2*d;
    CGFloat scale=std::min<CGFloat>(1,std::max<CGFloat>(.4,available/(236+610+285)));
    CGFloat lmin=236*scale,rmin=285*scale,cmin=610*scale;
    left=std::clamp<CGFloat>(left,lmin,std::max(lmin,available-cmin-rmin));
    right=std::clamp<CGFloat>(right,rmin,std::max(rmin,available-left-cmin));
    CGFloat center=std::max<CGFloat>(1,available-left-right);
    split.subviews[0].frame=NSMakeRect(0,0,left,H);split.subviews[1].frame=NSMakeRect(left+d,0,center,H);split.subviews[2].frame=NSMakeRect(left+d+center+d,0,right,H);
    self.leftDivider.frame=NSMakeRect(left,0,d,H);self.rightDivider.frame=NSMakeRect(left+d+center,0,d,H);
    [split.window invalidateCursorRectsForView:self.leftDivider];[split.window invalidateCursorRectsForView:self.rightDivider];
    [self refreshWorkspaceWidths];
}
- (void)moveWorkspaceDivider:(NSInteger)divider to:(CGFloat)x{
    WorkspaceBody*split=self.workspaceSplit;if(split.subviews.count<5)return;
    CGFloat left=NSWidth(split.subviews[0].frame),right=NSWidth(split.subviews[2].frame),available=NSWidth(split.bounds)-20;
    CGFloat scale=std::min<CGFloat>(1,std::max<CGFloat>(.4,available/(236+610+285)));
    if(divider==0)left=std::clamp<CGFloat>(x,236*scale,std::max<CGFloat>(236*scale,available-right-610*scale));
    else right=std::clamp<CGFloat>(NSWidth(split.bounds)-x-10,285*scale,std::max<CGFloat>(285*scale,available-left-610*scale));
    [self layoutWorkspaceLeft:left right:right];
}
- (void)refreshWorkspaceWidths{
    NSScrollView*list=self.table.enclosingScrollView;
    if(list){CGFloat w=std::max<CGFloat>(215,list.contentSize.width);self.table.tableColumns.firstObject.width=w;NSInteger selected=[self selectedTrack];auto ids=arrangementSelected;settingTrackSelection=YES;[self.table reloadData];settingTrackSelection=NO;if(selected>=0)[self applyTrackSelection:ids primary:selected scroll:NO];}
    for(NSView*v in @[self.mixPanel,self.humanPanel]){NSScrollView*scroll=(NSScrollView*)v;NSView*doc=scroll.documentView;if(doc){CGFloat oldTop=MAX(0,NSHeight(doc.frame)-NSMaxY(scroll.contentView.bounds));[doc setFrameSize:NSMakeSize(MAX(254,scroll.contentSize.width),NSHeight(doc.frame))];[scroll.contentView scrollToPoint:NSMakePoint(0,MAX(0,NSHeight(doc.frame)-scroll.contentSize.height-oldTop))];[scroll reflectScrolledClipView:scroll.contentView];}}
    [self.mainCanvas resizeRows];
}
- (void)rememberWorkspaceWidths{
    WorkspaceBody*split=self.workspaceSplit;if(split.subviews.count<5)return;
    [NSUserDefaults.standardUserDefaults setDouble:NSWidth(split.subviews[0].frame) forKey:@"CiapoLeftPaneWidth"];[NSUserDefaults.standardUserDefaults setDouble:NSWidth(split.subviews[2].frame) forKey:@"CiapoRightPaneWidth"];
}
- (void)resetWorkspaceWidths:(id)sender{
    (void)sender;[self layoutWorkspaceLeft:242 right:318];[self rememberWorkspaceWidths];
}
- (NSSlider*)slider:(NSView*)v title:(NSString*)t y:(CGFloat)y min:(double)mi max:(double)ma value:(double)value tag:(NSInteger)tag{
    CGFloat w=v.bounds.size.width;NSTextField*caption=label(t,NSMakeRect(5,y,w-100,20),12,ink(),NSFontWeightMedium);caption.autoresizingMask=NSViewWidthSizable;[v addSubview:caption];NSTextField *val=label(@"",NSMakeRect(w-96,y,90,20),12,accent(),NSFontWeightMedium);val.alignment=NSTextAlignmentRight;val.autoresizingMask=NSViewMinXMargin;self.values[@(tag)]=val;[v addSubview:val];
    NSSlider*s=[NSSlider sliderWithValue:value minValue:mi maxValue:ma target:self action:@selector(sliderChanged:)];s.continuous=YES;s.tag=tag;s.frame=NSMakeRect(4,y-22,w-8,20);s.autoresizingMask=NSViewWidthSizable;[v addSubview:s];return s;
}
- (void)configureMenu{NSMenu*bar=[NSMenu new];NSMenuItem*app=[NSMenuItem new];[bar addItem:app];app.submenu=[NSMenu new];[app.submenu addItemWithTitle:@"Esci da Ciapò Studio" action:@selector(terminate:) keyEquivalent:@"q"];NSMenuItem*f=[NSMenuItem new];[bar addItem:f];f.submenu=[[NSMenu alloc]initWithTitle:@"File"];for(NSArray*a in @[@[@"Nuovo progetto…",@"newProject:",@"n"],@[@"Apri progetto…",@"openProject:",@"o"],@[@"Salva progetto",@"saveProject:",@"s"],@[@"Salva progetto con nome…",@"saveProjectAs:",@"S"],@[@"Apri MIDI…",@"openMidi:",@""],@[@"Aggiungi MIDI…",@"addMidi:",@"i"],@[@"Nuova traccia MIDI…",@"addEmptyTrack:",@""],@[@"Importa audio…",@"importAudio:",@"a"],@[@"Registra voce / termina",@"recordVoice:",@"r"],@[@"Esporta brano…",@"exportMix:",@"b"],@[@"Esporta MIDI · tutte le tracce…",@"exportAll:",@"e"],@[@"Esporta MIDI · traccia attiva…",@"exportSelected:",@""]]){NSMenuItem*it=[f.submenu addItemWithTitle:a[0] action:NSSelectorFromString(a[1]) keyEquivalent:a[2]];it.target=self;}NSMenuItem*ed=[NSMenuItem new];[bar addItem:ed];ed.submenu=[[NSMenu alloc]initWithTitle:@"Modifica"];for(NSArray*a in @[@[@"Annulla modifica",@"undoEdit:",@"z"],@[@"Taglia selezione",@"cutRegion:",@"x"],@[@"Copia selezione",@"copyRegion:",@"c"],@[@"Incolla",@"pasteRegion:",@"v"],@[@"Dividi selezione",@"splitRegion:",@"t"],@[@"Duplica selezione",@"duplicateRegion:",@"d"],@[@"Seleziona tutte le tracce",@"selectAllArrangement:",@""],@[@"Quantizzazione MIDI…",@"pianoQuantizeDialog:",@""],@[@"Tempo e sincronizzazione…",@"tempoDialog:",@""],@[@"Segna punto tempo al cursore…",@"addTempoAnchor:",@"k"],@[@"Allinea audio al metronomo…",@"alignAudioTempo:",@""],@[@"Metronomo segue l’esecuzione…",@"followRecordedTempo:",@""],@[@"Velocity MIDI…",@"pianoVelocityDialog:",@""],@[@"Modifica singola nota…",@"pianoNoteDialog:",@""],@[@"Aggiungi nota…",@"addScoreNote:",@""],@[@"Trasponi…",@"transposeDialog:",@""],@[@"Importa testo sincronizzato…",@"importTimedLyrics:",@""],@[@"Posizione audio…",@"audioOffset:",@""],@[@"Rimuovi traccia audio…",@"removeAudio:",@""]]){NSMenuItem*it=[ed.submenu addItemWithTitle:a[0] action:NSSelectorFromString(a[1]) keyEquivalent:a[2]];it.target=self;}NSMenuItem*vw=[NSMenuItem new];[bar addItem:vw];vw.submenu=[[NSMenu alloc]initWithTitle:@"Vista"];NSMenuItem*mx=[vw.submenu addItemWithTitle:@"Mostra/Nascondi Mixer" action:@selector(toggleMixer:) keyEquivalent:@"m"];mx.target=self;NSMenuItem*er=[vw.submenu addItemWithTitle:@"Apri editor traccia" action:@selector(openTrackEditor:) keyEquivalent:@""];er.target=self;NSMenuItem*layout=[vw.submenu addItemWithTitle:@"Ripristina larghezze pannelli" action:@selector(resetWorkspaceWidths:) keyEquivalent:@""];layout.target=self;NSApp.mainMenu=bar;}
- (NSEvent*)keyEvent:(NSEvent*)e{if(loaded&&!busy&&viewMode==0&&(e.window.firstResponder==self.mainCanvas||e.window.firstResponder==self.table)&&(e.modifierFlags&(NSEventModifierFlagCommand|NSEventModifierFlagControl))&&[[e.charactersIgnoringModifiers lowercaseString] isEqual:@"a"]){[self selectAllArrangement:nil];return nil;}if(loaded&&!busy&&e.window.firstResponder==self.canvas&&[self.canvas isPiano]&&(e.modifierFlags&NSEventModifierFlagCommand)&&!(e.modifierFlags&(NSEventModifierFlagControl|NSEventModifierFlagOption))&&[[e.charactersIgnoringModifiers lowercaseString] isEqual:@"a"]){[self.canvas selectAllPianoNotes];return nil;}if((e.window!=self.window&&e.window!=self.editorWindow&&e.window!=self.mixerWindow&&(![self.pluginWindows.allValues containsObject:e.window]||(e.keyCode!=48&&e.keyCode!=49)))||!loaded||busy||(e.modifierFlags&(NSEventModifierFlagCommand|NSEventModifierFlagControl|NSEventModifierFlagOption)))return e;NSResponder*r=e.window.firstResponder;if([r isKindOfClass:[NSTextView class]]&&[(NSTextView*)r isFieldEditor])return e;
    if(r==self.canvas&&[self.canvas isPiano]&&[self.canvas hasSelectedPianoNote]&&(e.keyCode>=123&&e.keyCode<=126)){BOOL fine=(e.modifierFlags&NSEventModifierFlagShift)!=0;Tick step=fine?1:std::max<Tick>(1,llround(working.ppq*(self.canvas.pianoGrid>0?self.canvas.pianoGrid:.25)));int pitch=e.keyCode==126?(fine?12:1):e.keyCode==125?(fine?-12:-1):0;Tick ticks=e.keyCode==123?-step:e.keyCode==124?step:0;[self.canvas nudgePianoBy:pitch ticks:ticks];return nil;}
    if((e.keyCode==51||e.keyCode==117)&&r==self.canvas&&[self.canvas hasSelectedPianoNote]){[self.canvas deleteSelectedPianoNote];return nil;}
    if((e.keyCode==51||e.keyCode==117)&&viewMode<2&&[self.canvas hasRange]){[self deleteRegion:nil];return nil;}if(e.keyCode==48||e.keyCode==49){if(!e.isARepeat)[self toggle:nil];return nil;}if(e.keyCode==123){[self seek:cursor-4 resume:YES];return nil;}if(e.keyCode==124){[self seek:cursor+4 resume:YES];return nil;}if(e.keyCode==115){[self toStart:nil];return nil;}if(e.keyCode==119){[self seek:(double)working.end()/working.ppq resume:NO];return nil;}return e;}
- (void)message:(NSString*)s{self.status.stringValue=s?:@"Errore sconosciuto";}
- (NSInteger)selectedTrack{
    if(lastSelectedTrack>=0&&arrangementSelected.count(lastSelectedTrack)&&std::find(visibleTracks.begin(),visibleTracks.end(),(size_t)lastSelectedTrack)!=visibleTracks.end())return lastSelectedTrack;
    NSInteger r=self.table.selectedRow;if(r>=0&&r<(NSInteger)visibleTracks.size())return (NSInteger)visibleTracks[r];
    return -1;
}
- (ChannelStrip*)selectedStrip{NSInteger i=[self selectedTrack];return i<0?nil:self.strips[@(i)];}
- (void)applyTrackSelection:(const std::set<size_t>&)ids primary:(NSInteger)primary scroll:(BOOL)scroll{
    std::set<size_t> chosen;NSMutableIndexSet*rows=[NSMutableIndexSet indexSet];for(size_t j=0;j<visibleTracks.size();j++)if(ids.count(visibleTracks[j])){chosen.insert(visibleTracks[j]);[rows addIndex:j];}
    if(chosen.empty()&&!visibleTracks.empty()){size_t i=(primary>=0&&std::find(visibleTracks.begin(),visibleTracks.end(),(size_t)primary)!=visibleTracks.end())?primary:visibleTracks.front();chosen.insert(i);[rows addIndex:std::find(visibleTracks.begin(),visibleTracks.end(),i)-visibleTracks.begin()];}
    if(primary<0||!chosen.count(primary))primary=chosen.empty()?-1:(NSInteger)*chosen.begin();
    arrangementSelected=std::move(chosen);lastSelectedTrack=primary;
    settingTrackSelection=YES;[self.table selectRowIndexes:rows byExtendingSelection:NO];settingTrackSelection=NO;
    if(scroll&&primary>=0){auto at=std::find(visibleTracks.begin(),visibleTracks.end(),(size_t)primary);if(at!=visibleTracks.end())[self.table scrollRowToVisible:at-visibleTracks.begin()];}
    [self syncInspector];[self.mainCanvas setNeedsDisplay:YES];
}
- (void)toggleTrackRow:(NSInteger)row{if(row<0||row>=(NSInteger)visibleTracks.size()||busy)return;auto ids=arrangementSelected;size_t i=visibleTracks[row];if(ids.count(i))ids.erase(i);else ids.insert(i);[self applyTrackSelection:ids primary:i scroll:NO];}
- (void)selectAllArrangement:(id)sender{(void)sender;if(!loaded||busy)return;std::set<size_t> ids(visibleTracks.begin(),visibleTracks.end());[self applyTrackSelection:ids primary:[self selectedTrack] scroll:NO];[self message:[NSString stringWithFormat:@"%lu tracce selezionate",(unsigned long)ids.size()]];}
- (void)selectTrackIndex:(NSInteger)i{if(i>=0&&std::find(visibleTracks.begin(),visibleTracks.end(),(size_t)i)!=visibleTracks.end())[self applyTrackSelection:std::set<size_t>{(size_t)i} primary:i scroll:YES];}
- (void)reloadTrackRows{NSInteger i=[self selectedTrack];auto ids=arrangementSelected;settingTrackSelection=YES;[self.table reloadData];settingTrackSelection=NO;if(i>=0)[self applyTrackSelection:ids primary:i scroll:NO];}
- (void)refreshTracks:(NSInteger)select{
    NSInteger keep=select>=0?select:[self selectedTrack];auto prior=visibleTracks;visibleTracks.clear();
    for(size_t i:prior)if(i<working.tracks.size()&&working.tracks[i].musical()&&std::find(visibleTracks.begin(),visibleTracks.end(),i)==visibleTracks.end())visibleTracks.push_back(i);
    for(size_t i=0;i<working.tracks.size();i++)if(working.tracks[i].musical()&&std::find(visibleTracks.begin(),visibleTracks.end(),i)==visibleTracks.end())visibleTracks.push_back(i);
    lastSelectedTrack=-1;settingTrackSelection=YES;[self.table reloadData];settingTrackSelection=NO;
    if(!visibleTracks.empty()){if(keep<0||std::find(visibleTracks.begin(),visibleTracks.end(),(size_t)keep)==visibleTracks.end())keep=visibleTracks[0];[self selectTrackIndex:keep];}
    [self syncInspector];
}
- (NSInteger)numberOfRowsInTableView:(NSTableView*)v{(void)v;return visibleTracks.size();}
- (CGFloat)tableView:(NSTableView*)tableView heightOfRow:(NSInteger)row{
    (void)tableView;if(row<0||row>=(NSInteger)visibleTracks.size())return 108;
    return [self.mainCanvas rowHeight:visibleTracks[row] count:visibleTracks.size()];
}
- (NSTableRowView*)tableView:(NSTableView*)tableView rowViewForRow:(NSInteger)row{(void)tableView;(void)row;return [CiapoTrackRow new];}
- (void)trackScrollChanged:(NSNotification*)n{
    if(self.syncingTrackScroll||viewMode!=0||!self.mainCanvas.overview||!self.trackScroll||!self.canvasScroll)return;
    NSClipView*from=n.object;NSScrollView*dest=from==self.trackScroll.contentView?self.canvasScroll:self.trackScroll;
    if(from!=self.trackScroll.contentView&&from!=self.canvasScroll.contentView)return;
    self.syncingTrackScroll=YES;NSPoint point=dest.contentView.bounds.origin;point.y=from.bounds.origin.y;
    [dest.contentView scrollToPoint:point];[dest reflectScrolledClipView:dest.contentView];self.syncingTrackScroll=NO;
}
- (void)refreshTrackHeight:(NSInteger)idx{
    for(size_t j=0;j<visibleTracks.size();j++)if(visibleTracks[j]==(size_t)idx){
        NSIndexSet*rows=[NSIndexSet indexSetWithIndex:j];[NSAnimationContext beginGrouping];NSAnimationContext.currentContext.duration=0;[self.table noteHeightOfRowsWithIndexesChanged:rows];[NSAnimationContext endGrouping];
        [self.table reloadDataForRowIndexes:rows columnIndexes:[NSIndexSet indexSetWithIndex:0]];break;
    }
}
- (NSView*)tableView:(NSTableView*)v viewForTableColumn:(NSTableColumn*)column row:(NSInteger)row{
    (void)v;if(row<0||row>=(NSInteger)visibleTracks.size())return nil;
    NSInteger i=visibleTracks[row];Track &tr=working.tracks[i];ChannelStrip*s=self.strips[@(i)];AudioClip*clip=self.clips[@(i)];
    CGFloat h=[self tableView:v heightOfRow:row],w=std::max<CGFloat>(215,column.width);BOOL detailed=h>=100,compact=h>=72;
    NSView*cell=[[NSView alloc]initWithFrame:NSMakeRect(0,0,w,h)];NSView*stripe=box(NSMakeRect(5,5,3,h-10),trackColor(row));stripe.layer.cornerRadius=1.5;stripe.autoresizingMask=NSViewHeightSizable;[cell addSubview:stripe];
    NSTextField*title=label([NSString stringWithFormat:@"%@ %@",[self trackIcon:i],trackName(working,i)],NSMakeRect(14,h-20,w-48,18),12,ink(),NSFontWeightSemibold);title.autoresizingMask=NSViewWidthSizable|NSViewMinYMargin;[cell addSubview:title];
    NSButton*rename=btn(@"✎",NSMakeRect(w-30,h-22,24,20),self,@selector(renameRow:));rename.tag=i;rename.identifier=@"renameButton";rename.toolTip=@"Rinomina traccia";rename.bordered=NO;rename.contentTintColor=dim();rename.autoresizingMask=NSViewMinXMargin|NSViewMinYMargin;[cell addSubview:rename];
    if(detailed){NSTextField*type=label(clip?@"Audio · regioni":s.instrument?s.instrument.name:@"MIDI",NSMakeRect(14,h-42,w-26,15),10,dim());type.autoresizingMask=NSViewWidthSizable|NSViewMinYMargin;[cell addSubview:type];}
    if(compact){CGFloat cy=detailed?h-64:h-47;CGFloat half=(w-32)/2.;
        [cell addSubview:label(@"VOL",NSMakeRect(14,cy+10,29,13),9,dim(),NSFontWeightMedium)];
        NSTextField*gv=label([NSString stringWithFormat:@"%.0f dB",s.gainDB],NSMakeRect(45,cy+10,half-32,13),9,ink());gv.identifier=@"gainValue";[cell addSubview:gv];
        NSSlider*g=trackSlider(s?s.gainDB:-3,-60,6,self,@selector(rowMixSlider:));g.tag=i*10+1;g.frame=NSMakeRect(14,cy-3,half-3,15);g.toolTip=@"Volume";g.enabled=s&&!busy;[cell addSubview:g];
        CGFloat px=14+half+6;[cell addSubview:label(@"PAN",NSMakeRect(px,cy+10,29,13),9,dim(),NSFontWeightMedium)];
        NSTextField*pv=label(fabs(s.pan)<.02?@"C":[NSString stringWithFormat:@"%@ %.0f",s.pan<0?@"L":@"R",fabs(s.pan)*100],NSMakeRect(px+31,cy+10,half-31,13),9,ink());pv.identifier=@"panValue";[cell addSubview:pv];
        NSSlider*pan=trackSlider(s.pan,-1,1,self,@selector(rowMixSlider:));pan.tag=i*10+2;pan.frame=NSMakeRect(px,cy-3,half-5,15);pan.toolTip=@"Panoramica";pan.enabled=s&&!busy;[cell addSubview:pan];
    }
    CGFloat controlsY=detailed?h-91:compact?3:2;
    NSButton*fx=btn([NSString stringWithFormat:@"FX %lu ＋",(unsigned long)(s.fx.count+(s.insert?1:0)+(s.eqOn?1:0)+(s.compOn?1:0))],NSMakeRect(12,controlsY,89,20),self,@selector(rowFX:));fx.tag=i;fx.identifier=@"fxButton";fx.toolTip=@"Gestisci effetti";fx.bordered=NO;fx.contentTintColor=dim();[cell addSubview:fx];
    NSButton*m=[NSButton buttonWithTitle:@"M" target:self action:@selector(rowMixToggle:)];[m setButtonType:NSButtonTypePushOnPushOff];m.tag=i*10+1;m.identifier=@"muteToggle";m.state=tr.muted?NSControlStateValueOn:NSControlStateValueOff;m.frame=NSMakeRect(w-77,controlsY,30,19);m.bordered=NO;m.toolTip=@"Mute";m.autoresizingMask=NSViewMinXMargin;[cell addSubview:m];
    NSButton*so=[NSButton buttonWithTitle:@"S" target:self action:@selector(rowMixToggle:)];[so setButtonType:NSButtonTypePushOnPushOff];so.tag=i*10+2;so.identifier=@"soloToggle";so.state=s.solo?NSControlStateValueOn:NSControlStateValueOff;so.frame=NSMakeRect(w-42,controlsY,30,19);so.bordered=NO;so.toolTip=@"Solo";so.autoresizingMask=NSViewMinXMargin;[cell addSubview:so];
    [self styleTrackToggle:m];[self styleTrackToggle:so];for(NSControl*c in @[m,so,fx,rename])c.enabled=s&&!busy;
    return cell;
}
- (void)styleTrackToggle:(NSButton*)b{BOOL on=b.state==NSControlStateValueOn;b.wantsLayer=YES;b.layer.cornerRadius=3;b.layer.backgroundColor=(on?rgb(106,122,113):rgb(48,52,56)).CGColor;b.layer.borderWidth=.5;b.layer.borderColor=rgb(89,96,98).CGColor;b.contentTintColor=on?ink():dim();}
- (void)tableViewSelectionDidChange:(NSNotification*)n{(void)n;if(settingTrackSelection)return;NSInteger r=self.table.selectedRow;if(r<0||r>=(NSInteger)visibleTracks.size())return;std::set<size_t> chosen;for(NSUInteger j=self.table.selectedRowIndexes.firstIndex;j!=NSNotFound;j=[self.table.selectedRowIndexes indexGreaterThanIndex:j])if(j<visibleTracks.size())chosen.insert(visibleTracks[j]);arrangementSelected=std::move(chosen);lastSelectedTrack=visibleTracks[r];[self syncInspector];[self.mainCanvas setNeedsDisplay:YES];}
- (void)rowMixSlider:(NSSlider*)sender{
    NSInteger i=sender.tag/10;ChannelStrip*s=self.strips[@(i)];if(!s||busy)return;
    if(sender.tag%10==1)s.gainDB=sender.floatValue;else s.pan=sender.floatValue;
    BOOL any=NO;for(size_t j:visibleTracks)if(self.strips[@(j)].solo)any=YES;
    [s applyVolume:stripAudible(working.tracks[i].muted,s.solo,any)];
    for(NSView*v in sender.superview.subviews)if([v isKindOfClass:[NSTextField class]]){
        if([v.identifier isEqual:@"gainValue"])((NSTextField*)v).stringValue=[NSString stringWithFormat:@"%.0f dB",s.gainDB];
        else if([v.identifier isEqual:@"panValue"])((NSTextField*)v).stringValue=fabs(s.pan)<.02?@"C":[NSString stringWithFormat:@"%@ %.0f",s.pan<0?@"L":@"R",fabs(s.pan)*100];}
    if([self selectedTrack]==i){self.trackGain.floatValue=s.gainDB;self.pan.floatValue=s.pan;[self updateValueLabels];}
    [self refreshChannelControls:i skip:sender];
}
- (void)rowMixToggle:(NSButton*)sender{NSInteger i=sender.tag/10;ChannelStrip*s=self.strips[@(i)];if(!s||busy)return;if(sender.tag%10==1)working.tracks[i].muted=sender.state==NSControlStateValueOn;else s.solo=sender.state==NSControlStateValueOn;[self applyMix];[self syncInspector];}
- (void)inspectorMode:(NSSegmentedControl*)sender{self.mixPanel.hidden=sender.selectedSegment!=0;self.humanPanel.hidden=sender.selectedSegment!=1;}
- (void)canvasMode:(NSSegmentedControl*)sender{[self.canvas cancelPianoInteraction];[self stopPianoPreview];if(self.editorWindow)[self closeRegionEditor:nil];viewMode=sender.selectedSegment;self.canvas.overview=viewMode==0;self.canvasScroll.hidden=viewMode>=2;self.regionTools.hidden=viewMode>=2;self.notation.hidden=viewMode<2;self.scoreTools.hidden=viewMode!=2;self.leadTools.hidden=viewMode!=3;self.notation.lead=viewMode==3;self.notation.page=0;[self updateMainEditTools];[self syncInspector];}
- (void)syncInspector{NSInteger i=[self selectedTrack];ChannelStrip*s=[self selectedStrip];BOOL have=s!=nil;BOOL audio=self.clips[@(i)]!=nil;if(audio&&viewMode==2){viewMode=1;self.modeControl.selectedSegment=1;self.canvas.overview=NO;self.canvasScroll.hidden=NO;self.regionTools.hidden=NO;self.notation.hidden=YES;self.scoreTools.hidden=YES;self.leadTools.hidden=YES;}self.canvas.clips=self.clips;self.canvas.midi=loaded?&working:nullptr;if(self.canvas.selectionTrack!=i)[self.canvas clearRange];self.canvas.track=i;self.canvas.trackIcons=self.trackIcons;self.canvas.trackOrder=&visibleTracks;[self.canvas resizeRows];if(self.mainCanvas!=self.canvas){self.mainCanvas.midi=loaded?&working:nullptr;self.mainCanvas.clips=self.clips;self.mainCanvas.track=i;self.mainCanvas.trackIcons=self.trackIcons;self.mainCanvas.trackOrder=&visibleTracks;[self.mainCanvas resizeRows];}self.trackTitle.stringValue=viewMode==0&&arrangementSelected.size()>1?[NSString stringWithFormat:@"Arrangiamento · %lu tracce",(unsigned long)arrangementSelected.size()]:viewMode==2?@"Score":viewMode==3?@"Accordi e testo":viewMode==0?@"Arrangiamento":audio?@"Forma d’onda":i>=0?[NSString stringWithFormat:@"Piano roll · %@",trackName(working,i)]:@"Piano roll";self.inspectorTitle.stringValue=i>=0?trackName(working,i):@"Canale selezionato";[self syncPianoTools];
    for(NSControl*c in @[self.instrumentMenu,self.effectMenu,self.channelMenu,self.mute,self.solo,self.eqOn,self.insertOn,self.trackGain,self.pan,self.low,self.mid,self.high,self.timing,self.velocity,self.duration,self.applyAll,self.applyTrack,self.resetButton,self.protect])c.enabled=have&&!busy;
    self.instrumentMenu.enabled=have&&!audio&&!busy;self.channelMenu.enabled=have&&!audio&&!busy;self.applyTrack.enabled=have&&!audio&&!busy;self.audioPositionButton.enabled=audio&&!busy;self.recordButton.enabled=recording||!busy;self.instrumentButton.enabled=have&&!audio&&s.instrument&&!busy;self.effectButton.enabled=have&&s.insert&&!busy;self.insertOn.enabled=have&&s.insert&&!busy;for(NSControl*c in @[self.compOn,self.threshold,self.headroom,self.makeup,self.attack,self.releaseSlider])c.enabled=have&&s.compressor&&!busy;
    self.playButton.enabled=sequenceValid&&!busy;self.exportMenu.enabled=loaded&&!busy;self.master.enabled=!busy;
    BOOL legacy=s&&(s.eqOn||s.compOn||s.insert);NSView*mixDoc=((NSScrollView*)self.mixPanel).documentView;
    for(NSView*v in mixDoc.subviews)if(v.frame.origin.y<self.channelMenu.frame.origin.y-5)v.hidden=!legacy;
    
    if(have){self.trackGain.floatValue=s.gainDB;self.pan.floatValue=s.pan;self.low.floatValue=s.low;self.mid.floatValue=s.mid;self.high.floatValue=s.high;self.threshold.floatValue=s.threshold;self.headroom.floatValue=s.headroom;self.makeup.floatValue=s.makeup;self.attack.floatValue=s.attack;self.releaseSlider.floatValue=s.releaseTime;self.mute.state=working.tracks[i].muted?NSControlStateValueOn:NSControlStateValueOff;self.solo.state=s.solo?NSControlStateValueOn:NSControlStateValueOff;self.eqOn.state=s.eqOn?NSControlStateValueOn:NSControlStateValueOff;self.compOn.state=s.compOn?NSControlStateValueOn:NSControlStateValueOff;self.insertOn.state=s.insertOn?NSControlStateValueOn:NSControlStateValueOff;[self.channelMenu selectItemAtIndex:working.tracks[i].route+1];}
    [self selectMenu:self.instrumentMenu unit:s.instrument list:self.instruments];[self selectMenu:self.effectMenu unit:s.insert list:self.effects];[self updateValueLabels];[self.canvas setNeedsDisplay:YES];[self refreshMixerPanel];if(viewMode>=2)[self refreshNotation];
}
- (void)selectMenu:(NSPopUpButton*)menu unit:(AVAudioUnit*)u list:(NSArray<NSValue*>*)list{NSInteger item=0;if(u){AudioComponentDescription a=u.audioComponentDescription;for(NSUInteger i=0;i<list.count;i++){AudioComponentDescription d;[list[i] getValue:&d size:sizeof(d)];if(a.componentType==d.componentType&&a.componentSubType==d.componentSubType&&a.componentManufacturer==d.componentManufacturer){item=i+1;break;}}}[menu selectItemAtIndex:item];}
- (void)updateValueLabels{NSArray<NSSlider*>*sl=@[self.trackGain,self.pan,self.low,self.mid,self.high,self.threshold,self.headroom,self.makeup,self.attack,self.releaseSlider,self.timing,self.velocity,self.duration];for(NSSlider*s in sl){double v=s.doubleValue;NSString*t;if(s.tag==2)t=fabs(v)<.015?@"Centro":[NSString stringWithFormat:@"%@ %.0f%%",v<0?@"L":@"R",fabs(v)*100];else if(s.tag==9||s.tag==10)t=[NSString stringWithFormat:@"%.0f ms",v*1000];else if(s.tag==11)t=[NSString stringWithFormat:@"±%.0f ms",v];else if(s.tag==12)t=[NSString stringWithFormat:@"±%.0f",v];else if(s.tag==13)t=[NSString stringWithFormat:@"±%.0f%%",v];else t=[NSString stringWithFormat:@"%+.1f dB",v];self.values[@(s.tag)].stringValue=t;}}
- (void)sliderChanged:(NSSlider*)sender{[self updateValueLabels];ChannelStrip*s=[self selectedStrip];if(!s||sender.tag>10)return;float v=sender.floatValue;switch(sender.tag){case 1:s.gainDB=v;break;case 2:s.pan=v;break;case 3:s.low=v;break;case 4:s.mid=v;break;case 5:s.high=v;break;case 6:s.threshold=v;break;case 7:s.headroom=v;break;case 8:s.makeup=v;break;case 9:s.attack=v;break;case 10:s.releaseTime=v;break;}if(sender.tag<=2)[self applyMix];else [self updateStripEffects:s];}
- (void)preset:(NSButton*)sender{if(sender.tag==0){self.timing.doubleValue=12;self.velocity.doubleValue=7;self.duration.doubleValue=5;}else if(sender.tag==1){self.timing.doubleValue=16;self.velocity.doubleValue=4;self.duration.doubleValue=8;}else{self.timing.doubleValue=5;self.velocity.doubleValue=3;self.duration.doubleValue=2;}[self updateValueLabels];}
- (void)mixToggle:(NSButton*)sender{NSInteger i=[self selectedTrack];if(i<0)return;ChannelStrip*s=self.strips[@(i)];BOOL on=sender.state==NSControlStateValueOn;switch(sender.tag){case 1:working.tracks[i].muted=on;break;case 2:s.solo=on;break;case 3:s.eqOn=on;break;case 4:s.compOn=on;break;case 5:s.insertOn=on;break;}if(sender.tag<=2)[self applyMix];else [self updateStripEffects:s];}
- (void)updateStripEffects:(ChannelStrip*)s{
    if(!s)return;
    @try{if(![s applyEffects]&&self.engine.isRunning)[self message:@"Alcuni parametri FX non sono stati accettati dall’Audio Unit"]; }
    @catch(NSException*x){[self message:x.reason];}
}
- (BOOL)applyAllEffects{
    BOOL ok=YES;
    for(ChannelStrip*s in self.strips.allValues){
        @try{if(![s applyEffects])ok=NO;}
        @catch(NSException*x){NSLog(@"FX: %@",x);ok=NO;}
    }
    return ok;
}
- (void)applyMix{
    BOOL any=NO;
    for(size_t i:visibleTracks)if(self.strips[@(i)].solo)any=YES;
    for(size_t i:visibleTracks){ChannelStrip*s=self.strips[@(i)];[s applyVolume:stripAudible(working.tracks[i].muted,s.solo,any)];}
    self.engine.mainMixerNode.outputVolume=self.master.floatValue;
    if(self.table.numberOfRows>0&&self.table.numberOfColumns>0)
        [self.table reloadDataForRowIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(0,self.table.numberOfRows)] columnIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(0,self.table.numberOfColumns)]];
    [self refreshMixerPanel];
}
- (void)masterChanged:(id)sender{(void)sender;if(busy)return;self.engine.mainMixerNode.outputVolume=self.master.floatValue;[self refreshMixerMaster];}
- (void)scan:(id)sender{(void)sender;if(busy)return;[self scanType:kAudioUnitType_MusicDevice list:self.instruments names:self.instrumentNames];[self scanType:kAudioUnitType_Effect list:self.effects names:self.effectNames];[self.instrumentMenu removeAllItems];[self.instrumentMenu addItemWithTitle:@"Nessuno strumento"];[self.instrumentMenu addItemsWithTitles:self.instrumentNames];[self.effectMenu removeAllItems];[self.effectMenu addItemWithTitle:@"Nessun effetto"];[self.effectMenu addItemsWithTitles:self.effectNames];[self syncInspector];[self message:[NSString stringWithFormat:@"%lu strumenti, %lu effetti AU rilevati",(unsigned long)self.instruments.count,(unsigned long)self.effects.count]];}
- (void)scanType:(OSType)type list:(NSMutableArray*)list names:(NSMutableArray<NSString*>*)names{[list removeAllObjects];[names removeAllObjects];AudioComponentDescription filter={};filter.componentType=type;AudioComponent comp=NULL;while((comp=AudioComponentFindNext(comp,&filter))){AudioComponentDescription d={};if(AudioComponentGetDescription(comp,&d)!=noErr)continue;CFStringRef cf=NULL;if(AudioComponentCopyName(comp,&cf)!=noErr||!cf)continue;NSString*name=CFBridgingRelease(cf);if([names containsObject:name])name=[NSString stringWithFormat:@"%@ (%lu)",name,(unsigned long)names.count+1];[names addObject:name];[list addObject:[NSValue valueWithBytes:&d objCType:@encode(AudioComponentDescription)]];}}
- (void)pause{[self.clickPlayer stop];if(transportRunning){cursor=TempoClock(working).beat(playStartSeconds+std::max(0.,NSProcessInfo.processInfo.systemUptime-playStarted));transportRunning=NO;}if(self.sequence.isPlaying)[self.sequence stop];for(AudioClip*c in self.clips.allValues)[c.player stop];[self panic];self.playButton.title=@"▶ Riproduci";}
- (void)panic{[self stopPianoPreview];for(ChannelStrip*s in self.strips.allValues)if(s.instrument){AudioUnit u=s.instrument.audioUnit;for(int c=0;c<16;c++){MusicDeviceMIDIEvent(u,0xb0|c,64,0,0);MusicDeviceMIDIEvent(u,0xb0|c,123,0,0);MusicDeviceMIDIEvent(u,0xb0|c,120,0,0);}}}
- (void)stop:(id)sender{(void)sender;if(recording){[self finishRecording];return;}if(self.offlineBounce){[self finishOfflineBounce:NO reason:@"Esportazione annullata"];return;}if(self.capture){[self finishBounce:NO];return;}if(busy)return;[self pause];cursor=0;if(self.sequence)self.sequence.currentPositionInBeats=0;[self tick:nil];}
- (void)toStart:(id)sender{(void)sender;[self seek:0 resume:YES];}
- (void)back:(id)sender{(void)sender;[self seek:cursor-4 resume:YES];}
- (void)forward:(id)sender{(void)sender;[self seek:cursor+4 resume:YES];}
- (void)seek:(double)b resume:(BOOL)resume{if(!loaded||busy)return;BOOL was=transportRunning;[self pause];cursor=std::clamp(b,0.,(double)working.end()/working.ppq);if(self.sequence)self.sequence.currentPositionInBeats=cursor;if(was&&resume&&cursor<(double)working.end()/working.ppq)[self startPlayback];[self tick:nil];}
- (void)toggle:(id)sender{(void)sender;if(!sequenceValid||busy)return;if(transportRunning){[self pause];[self message:@"In pausa"];return;}if(cursor>=(double)working.end()/working.ppq)cursor=0;[self startPlayback];}
- (void)startPlayback{
    if(!sequenceValid||busy)return;NSError*e=nil;if(!self.engine.isRunning&&![self.engine startAndReturnError:&e]){[self message:e.localizedDescription?:@"Impossibile avviare il dispositivo audio"];return;}
    @try{
        BOOL effectsOK=[self applyAllEffects];[self applyMix];[self installMixerTaps];
        playStartSeconds=TempoClock(working).seconds(cursor);NSMutableArray<AudioClip*>*scheduled=[NSMutableArray array];
        for(AudioClip*c in self.clips.allValues){
            if(![self.engine.attachedNodes containsObject:c.player]){[self message:@"Una traccia audio non è collegata al motore"];continue;}
            if([c scheduleFrom:playStartSeconds engineRate:[self.engine.mainMixerNode outputFormatForBus:0].sampleRate])[scheduled addObject:c];
        }
        // Audio-only sessions do not require a dummy sequencer or virtual MIDI notes.
        BOOL clickReady=[self scheduleClickFrom:playStartSeconds];BOOL midiOK=NO;if(self.sequence){self.sequence.currentPositionInBeats=cursor;[self.sequence prepareToPlay];midiOK=[self.sequence startAndReturnError:&e];}
        if(!midiOK&&!scheduled.count){[self message:e.localizedDescription?:@"Nessuna regione audio riproducibile dalla posizione corrente"];return;}
        BOOL manual=self.engine.isInManualRenderingMode;uint64_t host=mach_absolute_time()+[AVAudioTime hostTimeForSeconds:.01];
        AVAudioTime*t=[AVAudioTime timeWithHostTime:host];for(AudioClip*c in scheduled){if(manual)[c.player play];else [c.player playAtTime:t];}
        if(clickReady)[self playScheduledClickAt:host];playStarted=NSProcessInfo.processInfo.systemUptime+(manual?0:.01);transportRunning=YES;self.playButton.title=@"❚❚ Pausa";
        [self message:self.sequence&&!midiOK?@"Audio in riproduzione · sequencer MIDI non avviato":effectsOK?@"Riproduzione in corso":@"Riproduzione · alcuni parametri FX non sono stati accettati"];
    }@catch(NSException*x){[self pause];[self message:x.reason];}
}
- (void)tick:(NSTimer*)t{(void)t;if(!loaded)return;
    if(self.capture){MixCapture*c=self.capture;if(c->failed.load()){[self finishBounce:NO];return;}if(c->written.load()>=c.limit){[self finishBounce:YES];return;}double percent=100.*c->written.load()/std::max<int64_t>(1,c.limit);[self message:[NSString stringWithFormat:@"Esportazione WAV · %.0f%% · Stop per annullare",percent]];if(NSProcessInfo.processInfo.systemUptime-playStarted>TempoClock(working).seconds((double)working.end()/working.ppq)+12){[self finishBounce:NO];return;}}
    if(recording&&!self.recorder.isRecording){[self finishRecording];return;}
    if(transportRunning){cursor=TempoClock(working).beat(playStartSeconds+NSProcessInfo.processInfo.systemUptime-playStarted);if(!recording&&!self.capture&&cursor>(double)working.end()/working.ppq+.25){[self stop:nil];return;}}
    if(recording){cursor=TempoClock(working).beat(recordOffset+self.recorder.currentTime);[self message:[NSString stringWithFormat:@"● REC · %.1f s · Stop per terminare",self.recorder.currentTime]];}
    self.canvas.beat=cursor;[self.canvas resizeRows];[self.canvas setNeedsDisplay:YES];if(self.mainCanvas!=self.canvas){self.mainCanvas.beat=cursor;[self.mainCanvas resizeRows];[self.mainCanvas setNeedsDisplay:YES];}[self updateMixerMeters];if(viewMode>=2){self.notation.beat=cursor;if(transportRunning){NSInteger page=[self.notation pageForBeat:cursor];if(self.notation.page!=page){self.notation.page=page;[self updatePageLabels];}}[self.notation setNeedsDisplay:YES];}double secs=TempoClock(working).seconds(cursor);self.counter.stringValue=[NSString stringWithFormat:@"%02d:%02d · %.1f beat",(int)secs/60,(int)secs%60,cursor+1];self.tempo.title=[NSString stringWithFormat:@"%.1f BPM ▾",60000000./working.tempoAt((Tick)(cursor*working.ppq))];}
- (void)attach:(AVAudioNode*)node{if(node&&![self.engine.attachedNodes containsObject:node])[self.engine attachNode:node];}
- (void)rebuildGraph{[self removeMixerTaps];[self pause];[self.engine stop];self.sequence=nil;sequenceValid=NO;
    @try{for(AudioClip*c in self.clips.allValues){for(AVAudioNode*n in @[c.player,c.converter])if([self.engine.attachedNodes containsObject:n])[self.engine disconnectNodeOutput:n];}for(ChannelStrip*s in self.strips.allValues){for(AVAudioUnit*u in s.fx)if([self.engine.attachedNodes containsObject:u])[self.engine disconnectNodeOutput:u];for(AVAudioNode*n in @[(id)s.instrument?:[NSNull null],s.eq,(id)s.compressor?:[NSNull null],(id)s.insert?:[NSNull null],s.fader,s.mixer])if([n isKindOfClass:[AVAudioNode class]]&&[self.engine.attachedNodes containsObject:n])[self.engine disconnectNodeOutput:n];}
        double rate=[self.engine.mainMixerNode outputFormatForBus:0].sampleRate;
        AVAudioFormat*stereo=[[AVAudioFormat alloc]initStandardFormatWithSampleRate:rate>0?rate:44100 channels:2];
        for(size_t index:visibleTracks){
            NSNumber*i=@(index);ChannelStrip*s=self.strips[i];AudioClip*c=self.clips[i];
            if(!s||(!s.instrument&&!c))continue;
            if(c){[self attach:c.player];[self attach:c.converter];[self.engine connect:c.player to:c.converter format:c.file.processingFormat];}
            connectStrip(self.engine,s,c?(AVAudioNode*)c.converter:(AVAudioNode*)s.instrument,stereo);
        }
        [self prepareClick];[self applyMix];[self applyAllEffects];[self rebuildSequence];
    }@catch(NSException*e){[self message:e.reason];sequenceValid=NO;}[self syncInspector];[self installMixerTaps];}
- (void)rebuildSequence{
    notationDirty=YES;chartDirty=YES;[self pause];self.sequence=nil;sequenceValid=NO;if(!loaded||visibleTracks.empty()){[self syncInspector];return;}
    try{
        // Audio placeholders exist only to preserve project duration/track identity.
        // Include only real MIDI lanes in the sequencer; use the audio engine independently.
        Midi playback=working;std::vector<size_t>midiOrder;
        for(NSNumber*key in self.clips){size_t i=key.unsignedIntegerValue;if(i<playback.tracks.size()){auto&events=playback.tracks[i].events;events.erase(std::remove_if(events.begin(),events.end(),[](const Event&e){return !conductorEvent(e);}),events.end());}}
        for(size_t i:visibleTracks)if(!self.clips[@(i)]&&working.tracks[i].musical())midiOrder.push_back(i);std::sort(midiOrder.begin(),midiOrder.end());
        BOOL audioReady=self.clips.count>0;for(AudioClip*c in self.clips.allValues)if(![self.engine.attachedNodes containsObject:c.player]){audioReady=NO;break;}
        cursor=std::clamp(cursor,0.,(double)working.end()/working.ppq);
        if(midiOrder.empty()){sequenceValid=audioReady;[self syncInspector];[self tick:nil];return;}
        Midi normalized=sequencerMidi(playback);NSError*e=nil;self.sequence=[[AVAudioSequencer alloc]initWithAudioEngine:self.engine];
        if(![self.sequence loadFromData:dataFor(normalized) options:AVMusicSequenceLoadSMF_PreserveTracks error:&e]){self.sequence=nil;sequenceValid=audioReady;[self message:e.localizedDescription?:@"Sequencer MIDI non disponibile"];[self syncInspector];return;}
        NSArray<AVMusicTrack*>*tracks=self.sequence.tracks;NSInteger offset=tracks.count==midiOrder.size()+1?1:0;
        if(tracks.count!=midiOrder.size()+offset){self.sequence=nil;sequenceValid=audioReady;[self message:@"Impossibile associare le tracce MIDI agli strumenti · audio ancora disponibile"];[self syncInspector];return;}
        for(size_t j=0;j<midiOrder.size();j++){ChannelStrip*s=self.strips[@(midiOrder[j])];AVMusicTrack*t=tracks[j+offset];if(s.instrument){t.destinationAudioUnit=s.instrument;t.muted=NO;t.soloed=NO;}else t.muted=YES;}if(offset)tracks[0].muted=YES;
        self.sequence.currentPositionInBeats=cursor;sequenceValid=YES;
    }catch(const std::exception&e){[self message:ns(e.what())];}[self syncInspector];[self tick:nil];
}

- (void)refreshNotation {
    if(!loaded||[self selectedTrack]<0){self.notation.part=nullptr;self.notation.chart=nullptr;[self.notation setNeedsDisplay:YES];return;}
    try{
        self.notation.songTitle=self.sourceURL.lastPathComponent.stringByDeletingPathExtension?:@"Ciapò Studio";
        self.notation.chordEdits=self.chordEdits;self.notation.lyrics=self.lyrics;self.notation.lead=viewMode==3;self.notation.beat=cursor;
        if(viewMode==2){NSInteger idx=[self selectedTrack];if(notationDirty||scoreTrack!=idx||!self.notation.part){scorePart=makePart(working,idx,(int)scoreStaffMode,(int)scoreSnap,"Parte",scoreReadable);self.notation.part=&scorePart;notationDirty=NO;if(scoreTrack!=idx)self.notation.page=0;scoreTrack=idx;}}
        if(viewMode==3){if(chartDirty||!self.notation.chart){leadBars=chordChart(working,(int)chartDensity);self.notation.chart=&leadBars;chartDirty=NO;}}
        self.notation.page=std::clamp<NSInteger>(self.notation.page,0,[self.notation pageCount]-1);[self updatePageLabels];[self.notation setNeedsDisplay:YES];
    }catch(const std::exception&e){[self message:ns(e.what())];}
}
- (void)updatePageLabels {NSString*str=[NSString stringWithFormat:@"Pag. %ld / %ld",(long)self.notation.page+1,(long)[self.notation pageCount]];self.scorePageLabel.stringValue=str;self.leadPageLabel.stringValue=str;}
- (void)scoreSetting:(id)sender {(void)sender;scoreStaffMode=self.staffMenu.indexOfSelectedItem;scoreSnap=4>>self.rhythmMenu.indexOfSelectedItem;scoreReadable=self.readableScoreButton.state==NSControlStateValueOn;notationDirty=YES;self.notation.page=0;[self refreshNotation];}
- (void)densityChanged:(id)sender {(void)sender;chartDensity=1<<self.chordDensityMenu.indexOfSelectedItem;chartDirty=YES;[self refreshNotation];}
- (void)analyzeChords:(id)sender {(void)sender;if(!loaded)return;
    if(self.chordEdits.count){NSAlert*a=[NSAlert new];a.messageText=@"Ricalcolare gli accordi?";a.informativeText=@"Le correzioni manuali degli accordi verranno sostituite. Il testo rimane.";[a addButtonWithTitle:@"Ricalcola"];[a addButtonWithTitle:@"Annulla"];if([a runModal]!=NSAlertFirstButtonReturn)return;[self.chordEdits removeAllObjects];}
    chartDirty=YES;[self refreshNotation];[self message:@"Accordi suggeriti dalla combinazione delle tracce MIDI non percussive · puoi correggerli con doppio clic"];
}
- (void)previousPage:(id)sender {(void)sender;[self pause];self.notation.page=std::max<NSInteger>(0,self.notation.page-1);[self updatePageLabels];[self.notation setNeedsDisplay:YES];}
- (void)nextPage:(id)sender {(void)sender;[self pause];self.notation.page=std::min<NSInteger>([self.notation pageCount]-1,self.notation.page+1);[self updatePageLabels];[self.notation setNeedsDisplay:YES];}
- (void)exportNotationPDF:(id)sender {(void)sender;if(!loaded)return;BOOL lead=viewMode==3;[self refreshNotation];NSData *d=[self.notation pdfData];if(!d.length){[self message:@"Non è stato possibile generare il PDF"];return;}NSSavePanel*p=[NSSavePanel savePanel];p.allowedContentTypes=@[UTTypePDF];p.nameFieldStringValue=[NSString stringWithFormat:@"%@ - %@.pdf",self.sourceURL.lastPathComponent.stringByDeletingPathExtension,lead?@"Accordi e testo":trackName(working,[self selectedTrack])];if([p runModal]!=NSModalResponseOK)return;NSError*e=nil;if([d writeToURL:p.URL options:NSDataWritingAtomic error:&e])[self message:@"PDF multipagina esportato"];else [self message:e.localizedDescription];}
- (void)exportMusicXML:(id)sender {(void)sender;if(!loaded||[self selectedTrack]<0)return;
    NSAlert*a=[NSAlert new];a.messageText=@"Esporta partitura MusicXML";a.informativeText=@"Scegli una parte o tutte le tracce melodiche. Le percussioni sono escluse dall'esportazione completa.";[a addButtonWithTitle:@"Traccia selezionata"];[a addButtonWithTitle:@"Tutte le parti"];[a addButtonWithTitle:@"Annulla"];NSModalResponse response=[a runModal];if(response==NSAlertThirdButtonReturn)return;
    try{std::vector<Part>parts;if(response==NSAlertFirstButtonReturn)parts.push_back(makePart(working,[self selectedTrack],(int)scoreStaffMode,(int)scoreSnap,"Parte",scoreReadable));else{for(size_t idx:visibleTracks)if(!self.clips[@(idx)]&&!percussion(working.tracks[idx]))parts.push_back(makePart(working,idx,0,(int)scoreSnap,trackName(working,idx).UTF8String,scoreReadable));}
        if(parts.empty()){[self message:@"Nessuna parte melodica da esportare"];return;}std::string xml=musicXML(parts,self.sourceURL.lastPathComponent.stringByDeletingPathExtension.UTF8String);NSData*d=[NSData dataWithBytes:xml.data() length:xml.size()];NSSavePanel*p=[NSSavePanel savePanel];p.allowedContentTypes=@[[UTType typeWithFilenameExtension:@"musicxml"]?:UTTypeXML];p.nameFieldStringValue=[NSString stringWithFormat:@"%@ - Partitura.musicxml",self.sourceURL.lastPathComponent.stringByDeletingPathExtension];if([p runModal]!=NSModalResponseOK)return;NSError*e=nil;if([d writeToURL:p.URL options:NSDataWritingAtomic error:&e])[self message:@"MusicXML esportato · importabile in un editor di notazione"];else [self message:e.localizedDescription];
    }catch(const std::exception&e){[self message:ns(e.what())];}}
- (void)editChordBar:(NSInteger)idx {if(busy||idx<0||idx>=(NSInteger)leadBars.size())return;[self pause];
    NSAlert*a=[NSAlert new];a.messageText=[NSString stringWithFormat:@"Battuta %ld",(long)idx+1];a.informativeText=@"Correggi gli accordi suggeriti e inserisci la riga del testo qui sotto.";NSView*v=[[NSView alloc]initWithFrame:NSMakeRect(0,0,405,102)];[v addSubview:label(@"Accordi",NSMakeRect(0,80,400,20),12,ink(),NSFontWeightSemibold)];NSTextField*c=[[NSTextField alloc]initWithFrame:NSMakeRect(0,54,405,26)];c.stringValue=self.chordEdits[@(idx)]?:displayChord(leadBars[idx]);[v addSubview:c];[v addSubview:label(@"Testo",NSMakeRect(0,28,400,20),12,ink(),NSFontWeightSemibold)];NSTextField*l=[[NSTextField alloc]initWithFrame:NSMakeRect(0,1,405,26)];l.stringValue=self.lyrics[@(idx)]?:@"";[v addSubview:l];a.accessoryView=v;[a addButtonWithTitle:@"Applica"];[a addButtonWithTitle:@"Annulla"];if([a runModal]!=NSAlertFirstButtonReturn)return;[self rememberEdit];self.chordEdits[@(idx)]=c.stringValue;self.lyrics[@(idx)]=l.stringValue;[self.notation setNeedsDisplay:YES];}
- (NSString*)currentLyrics {NSMutableArray*a=[NSMutableArray array];NSInteger last=-1;for(NSNumber*i in self.lyrics)last=std::max<NSInteger>(last,i.integerValue);for(NSInteger i=0;i<=last;i++)[a addObject:self.lyrics[@(i)]?:@""];return [a componentsJoinedByString:@"\n"];}
- (void)editLyrics:(id)sender {(void)sender;if(!loaded||busy)return;[self lyricsDialog:[self currentLyrics] fromAI:NO];}
- (NSString*)suggestLines:(NSString*)text {NSMutableArray*lines=[NSMutableArray array];for(NSString*l in [text componentsSeparatedByCharactersInSet:[NSCharacterSet newlineCharacterSet]]){NSMutableArray*w=[NSMutableArray array];for(NSString*a in [l componentsSeparatedByCharactersInSet:[NSCharacterSet whitespaceCharacterSet]])if(a.length)[w addObject:a];if(w.count==0)continue;for(NSUInteger i=0;i<w.count;i+=7)[lines addObject:[[w subarrayWithRange:NSMakeRange(i,MIN((NSUInteger)7,w.count-i))]componentsJoinedByString:@" "]];}return [lines componentsJoinedByString:@"\n"];}
- (void)lyricsDialog:(NSString*)initial fromAI:(BOOL)ai {if(!loaded)return;[self pause];NSString*content=initial?:@"";while(YES){NSAlert*a=[NSAlert new];a.messageText=ai?@"Rivedi il testo estratto dalla voce":@"Testo del brano";a.informativeText=@"Una riga corrisponde a una battuta, partendo dalla prima. Lascia righe vuote durante introduzioni e pause. Il riconoscimento propone l’allineamento dai tempi rilevati: verifica e correggi soprattutto nel canto.";NSScrollView*scroll=[[NSScrollView alloc]initWithFrame:NSMakeRect(0,0,460,260)];scroll.hasVerticalScroller=YES;scroll.borderType=NSBezelBorder;NSTextView*t=[[NSTextView alloc]initWithFrame:scroll.bounds];t.minSize=NSMakeSize(0,260);t.verticallyResizable=YES;t.autoresizingMask=NSViewWidthSizable;t.font=[NSFont systemFontOfSize:13];t.string=content;scroll.documentView=t;a.accessoryView=scroll;[a addButtonWithTitle:@"Applica al leggio"];[a addButtonWithTitle:@"Annulla"];[a addButtonWithTitle:@"Importa TXT…"];NSModalResponse r=[a runModal];content=t.string;if(r==NSAlertThirdButtonReturn){NSOpenPanel*p=[NSOpenPanel openPanel];p.allowedContentTypes=@[UTTypePlainText];if([p runModal]==NSModalResponseOK){NSError*e=nil;NSString*s=[NSString stringWithContentsOfURL:p.URL encoding:NSUTF8StringEncoding error:&e];if(s)content=s;else [self message:e.localizedDescription];}continue;}if(r==NSAlertFirstButtonReturn){NSArray*lines=[content componentsSeparatedByCharactersInSet:[NSCharacterSet newlineCharacterSet]];if(lines.count>leadBars.size()&&leadBars.size()){NSAlert*warn=[NSAlert new];warn.messageText=@"Il testo ha più righe delle battute";warn.informativeText=@"Le righe eccedenti non compaiono nel leggio. Puoi unire più parole nella stessa battuta.";[warn addButtonWithTitle:@"Continua"];[warn addButtonWithTitle:@"Torna al testo"];if([warn runModal]!=NSAlertFirstButtonReturn)continue;}[self rememberEdit];[self.lyrics removeAllObjects];for(NSUInteger i=0;i<lines.count;i++)self.lyrics[@(i)]=lines[i];[self.notation setNeedsDisplay:YES];[self message:@"Testo applicato; doppio clic su una battuta per correggere l'allineamento"]; }return;}}
#include "VoiceOperations.h"
- (void)channelChanged:(id)sender{(void)sender;NSInteger i=[self selectedTrack];if(i<0||busy||self.clips[@(i)])return;working.tracks[i].route=(int)self.channelMenu.indexOfSelectedItem-1;[self rebuildSequence];}
- (void)closeEditors{for(NSWindow*w in self.pluginWindows.allValues)[w close];[self.pluginWindows removeAllObjects];[self.factories removeAllObjects];}
- (void)newEngine{arrangementSelected.clear();tempoAnchors.clear();if(transcribing)[self clearVoiceRun];[self closeRegionEditor:nil];[self removeMixerTaps];[self pause];[self closeEditors];[self.engine stop];self.sequence=nil;sequenceValid=NO;[self.strips removeAllObjects];[self.clips removeAllObjects];self.clickPlayer=nil;self.engine=[AVAudioEngine new];visibleTracks.clear();[self.trackIcons removeAllObjects];cursor=0;lastSelectedTrack=-1;clipboardKind=0;pianoClipboard.clear();[self.canvas resetView];}
- (void)ensureStrips{for(size_t i:visibleTracks)if(!self.strips[@(i)]){@try{ChannelStrip*s=[ChannelStrip new];if(!self.clips[@(i)])s.instrument=defaultInstrument();self.strips[@(i)]=s;}@catch(NSException*e){[self message:e.reason];}}}
- (void)openMidi:(id)sender{(void)sender;[self importMidi:NO];}
- (void)addMidi:(id)sender{(void)sender;[self importMidi:loaded];}
- (void)importMidi:(BOOL)append{if(busy)return;NSOpenPanel*p=[NSOpenPanel openPanel];p.allowedContentTypes=@[[UTType typeWithFilenameExtension:@"mid"],[UTType typeWithFilenameExtension:@"midi"]];p.allowsMultipleSelection=YES;p.canChooseDirectories=NO;p.message=append?@"Aggiungi file MIDI all'arrangiamento corrente":@"Apri uno o più file MIDI";if([p runModal]!=NSModalResponseOK)return;if(!append&&![self confirmReplace])return;
    try{std::vector<Midi> imports;for(NSURL*u in p.URLs){NSData*d=[NSData dataWithContentsOfURL:u];if(!d.length)throw std::runtime_error("MIDI vuoto o non leggibile");auto b=(const uint8_t*)d.bytes;imports.push_back(read(Bytes(b,b+d.length)));}
        Midi next=append?working:imports[0],source=append?original:imports[0];size_t start=append?0:1;NSInteger firstAdded=append?(NSInteger)next.tracks.size():-1;
        for(size_t i=start;i<imports.size();i++){NSString*base=p.URLs[i].lastPathComponent.stringByDeletingPathExtension;appendMidi(next,imports[i],base.UTF8String);appendMidi(source,imports[i],base.UTF8String);}
        int musical=0;for(auto&t:next.tracks)if(t.musical())musical++;if(!musical)throw std::runtime_error("Nessuna traccia musicale nel MIDI");if(musical>32)throw std::runtime_error("Versione 0.6: massimo 32 tracce; importa un gruppo piu' piccolo");
        editUndo.clear();audioUndo.clear();[self.undoChords removeAllObjects];[self.undoMedia removeAllObjects];[self.undoLyrics removeAllObjects];if(!append){self.projectURL=nil;projectGeneration++;[self.chordEdits removeAllObjects];[self.lyrics removeAllObjects];[self newEngine];self.sourceURL=p.URLs.firstObject;self.fileName.stringValue=self.sourceURL.lastPathComponent;}else [self pause];working=std::move(next);original=std::move(source);loaded=YES;notationDirty=YES;chartDirty=YES;[self refreshTracks:firstAdded];[self ensureStrips];[self rebuildGraph];[self syncInspector];if(sequenceValid)[self message:[NSString stringWithFormat:@"%d tracce · %@",musical,append?@"MIDI aggiunti sul tempo del progetto":@"Pronto: strumenti e mixer indipendenti"]];
    }catch(const std::exception&e){[self message:ns(e.what())];}}
- (void)exportChoice:(NSPopUpButton*)sender{if(sender.indexOfSelectedItem==3)[self exportSelected:nil];else if(sender.indexOfSelectedItem==2)[self exportAll:nil];else if(sender.indexOfSelectedItem==1)[self exportMix:nil];}
- (void)exportAll:(id)sender{(void)sender;[self exportMidi:NO];}
- (void)exportSelected:(id)sender{(void)sender;[self exportMidi:YES];}
- (void)exportMidi:(BOOL)selected{if(!loaded||busy)return;NSInteger i=[self selectedTrack];if(selected&&(i<0||self.clips[@(i)])){[self message:@"Seleziona una traccia MIDI"];return;}BOOL haveMidi=NO;for(size_t j:visibleTracks)if(!self.clips[@(j)])haveMidi=YES;if(!haveMidi){[self message:@"Il progetto contiene solo tracce audio; usa Mix WAV"];return;}NSSavePanel*p=[NSSavePanel savePanel];p.allowedContentTypes=@[[UTType typeWithFilenameExtension:@"mid"]];p.nameFieldStringValue=[NSString stringWithFormat:@"%@ - Ciapo.mid",selected?trackName(working,i):self.sourceURL.lastPathComponent.stringByDeletingPathExtension];if([p runModal]!=NSModalResponseOK)return;try{std::set<size_t>keys;for(NSNumber*k in self.clips)keys.insert(k.unsignedIntegerValue);Midi m=selected?sequencerMidi(working,(int)i):ciapo::audio::withoutAudio(working,keys);NSError*e=nil;if([dataFor(m)writeToURL:p.URL options:NSDataWritingAtomic error:&e])[self message:@"MIDI esportato · mix ed effetti audio non inclusi nel formato MIDI"];else [self message:e.localizedDescription];}catch(const std::exception&e){[self message:ns(e.what())];}}
- (void)humanize:(NSButton*)sender{if(!loaded||busy||(sender.tag==1&&self.clips[@([self selectedTrack])]))return;try{Humanize o;o.timingMs=self.timing.doubleValue;o.velocity=self.velocity.doubleValue;o.lengthPct=self.duration.doubleValue;o.protectBelow=self.protect.state==NSControlStateValueOn?36:0;[self rememberEdit];Midi next=ciapo::humanize(working,o);for(size_t i=0;i<next.tracks.size();i++){next.tracks[i].route=working.tracks[i].route;next.tracks[i].muted=working.tracks[i].muted;}if(sender.tag==1){NSInteger i=[self selectedTrack];if(i<0)return;working.tracks[i]=std::move(next.tracks[i]);}else working=std::move(next);[self rebuildSequence];[self reloadTrackRows];if(sequenceValid)[self message:@"Humanize applicato alle note correnti · mix e strumenti mantenuti"];}catch(const std::exception&e){[self message:ns(e.what())];}}
- (void)resetMidi:(id)sender{(void)sender;if(!loaded||busy)return;[self rememberEdit];for(size_t i=0;i<original.tracks.size();i++){original.tracks[i].route=working.tracks[i].route;original.tracks[i].muted=working.tracks[i].muted;}working=original;[self rebuildSequence];[self reloadTrackRows];if(sequenceValid)[self message:@"Note originali ripristinate, mix mantenuto"];}
- (void)selectInstrument:(id)sender{(void)sender;[self chooseUnit:NO];}
- (void)selectEffect:(id)sender{(void)sender;[self chooseUnit:YES];}
- (void)chooseUnit:(BOOL)effect{NSInteger i=[self selectedTrack];if(i<0||busy||(!effect&&self.clips[@(i)]))return;NSPopUpButton*menu=effect?self.effectMenu:self.instrumentMenu;NSArray<NSValue*>*list=effect?self.effects:self.instruments;NSInteger n=menu.indexOfSelectedItem;if(n<0||n>(NSInteger)list.count)return;ChannelStrip*s=self.strips[@(i)];if(effect){if(n>0)[self addFXAt:i choice:n-1];return;}if(n==0){[self replaceUnit:nil strip:s index:i effect:NO];return;}
    AudioComponentDescription d;[list[n-1]getValue:&d size:sizeof(d)];busy=YES;[self syncInspector];[self message:@"Caricamento Audio Unit…"];
    [AVAudioUnit instantiateWithComponentDescription:d options:(AudioComponentInstantiationOptions)0 completionHandler:^(AVAudioUnit*u,NSError*e){dispatch_async(dispatch_get_main_queue(),^{self->busy=NO;if(!u){[self syncInspector];[self message:e.localizedDescription?:@"Impossibile caricare Audio Unit"];return;}BOOL resume=self->transportRunning;[self replaceUnit:u strip:s index:i effect:effect];if(resume&&self->sequenceValid)[self startPlayback];});}];}
- (void)replaceUnit:(AVAudioUnit*)u strip:(ChannelStrip*)s index:(NSInteger)i effect:(BOOL)effect{[self pause];[self.engine stop];self.sequence=nil;sequenceValid=NO;AVAudioUnit*old=effect?s.insert:s.instrument;NSString*k=[NSString stringWithFormat:@"AU-%ld-%p",(long)i,old];[self.pluginWindows[k]close];[self.pluginWindows removeObjectForKey:k];[self.factories removeObjectForKey:k];
    @try{if(old&&[self.engine.attachedNodes containsObject:old])[self.engine detachNode:old];BOOL oldInsertOn=s.insertOn;if(effect){s.insert=u;if(u)s.insertOn=YES;}else s.instrument=u;[self rebuildGraph];if(!sequenceValid&&u){if([self.engine.attachedNodes containsObject:u])[self.engine detachNode:u];if(effect){s.insert=old;s.insertOn=oldInsertOn;}else s.instrument=old;[self rebuildGraph];[self message:@"Audio Unit incompatibile con questa catena stereo · precedente ripristinato"];return;}if(sequenceValid)[self message:u?[NSString stringWithFormat:@"%@ · %@",trackName(working,i),u.name]:@"Audio Unit rimosso"];}@catch(NSException*ex){[self message:ex.reason];} }
- (void)openInstrument:(id)sender{(void)sender;[self openEditor:NO];}
- (void)openEffect:(id)sender{(void)sender;[self openEditor:YES];}
- (void)showEditor:(NSView*)view controller:(NSViewController*)controller unit:(AVAudioUnit*)unit key:(NSString*)key{if(!view){[self message:@"Questo Audio Unit non espone una finestra personalizzata."];return;}NSSize s=view.frame.size;if(s.width<100||s.height<100)s=NSMakeSize(850,580);NSWindow*w=[[NSWindow alloc]initWithContentRect:NSMakeRect(0,0,s.width,s.height)styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskResizable backing:NSBackingStoreBuffered defer:NO];w.releasedWhenClosed=NO;w.title=unit.name;if(controller)w.contentViewController=controller;else w.contentView=view;self.pluginWindows[key]=w;[w center];[w makeKeyAndOrderFront:nil];}
- (void)openEditor:(BOOL)effect{NSInteger i=[self selectedTrack];ChannelStrip*s=[self selectedStrip];[self openUnit:effect?s.insert:s.instrument track:i];}
- (void)openUnit:(AVAudioUnit*)u track:(NSInteger)i{if(!u)return;NSString*k=[NSString stringWithFormat:@"AU-%ld-%p",(long)i,u];if(self.pluginWindows[k]){[self.pluginWindows[k]makeKeyAndOrderFront:nil];return;}if(!self.engine.isRunning){NSError*e=nil;if(![self.engine startAndReturnError:&e]){[self message:e.localizedDescription];return;}[self applyAllEffects];[self applyMix];}
    AudioUnit au=u.audioUnit;UInt32 size=0;Boolean writable=false;if(AudioUnitGetPropertyInfo(au,kAudioUnitProperty_CocoaUI,kAudioUnitScope_Global,0,&size,&writable)==noErr&&size>=sizeof(AudioUnitCocoaViewInfo)){std::vector<uint8_t>buf(size);if(AudioUnitGetProperty(au,kAudioUnitProperty_CocoaUI,kAudioUnitScope_Global,0,buf.data(),&size)==noErr){AudioUnitCocoaViewInfo*v=(AudioUnitCocoaViewInfo*)buf.data();NSURL*url=(__bridge NSURL*)v->mCocoaAUViewBundleLocation;NSString*className=(__bridge NSString*)v->mCocoaAUViewClass[0];NSBundle*b=[NSBundle bundleWithURL:url];Class c=[b classNamed:className];NSView*view=nil;if(c&&[c instancesRespondToSelector:@selector(uiViewForAudioUnit:withSize:)]){id<AUCocoaUIBase>factory=[[c alloc]init];self.factories[k]=factory;view=[factory uiViewForAudioUnit:au withSize:NSMakeSize(1060,620)];}size_t n=(size-sizeof(CFURLRef))/sizeof(CFStringRef);for(size_t j=0;j<n;j++)if(v->mCocoaAUViewClass[j])CFRelease(v->mCocoaAUViewClass[j]);if(v->mCocoaAUViewBundleLocation)CFRelease(v->mCocoaAUViewBundleLocation);if(view){[self showEditor:view controller:nil unit:u key:k];return;}}}
    [u.AUAudioUnit requestViewControllerWithCompletionHandler:^(AUViewControllerBase*vc){dispatch_async(dispatch_get_main_queue(),^{ChannelStrip*current=self.strips[@(i)];if((current.instrument==u||current.insert==u||current.eq==u||current.compressor==u||[current.fx containsObject:u])&&!self.pluginWindows[k]){if(vc.view)[self showEditor:vc.view controller:vc unit:u key:k];else if(u.audioUnit){AUGenericView*v=[[AUGenericView alloc]initWithAudioUnit:u.audioUnit];[self showEditor:v controller:nil unit:u key:k];}}});}];}
#include "PianoOperations.h"
#include "WorkspacePanels.h"
#include "MixerOperations.h"
#include "StudioOperations.h"
#include "AudioOperations.h"
#include "RegionOperations.h"
#include "TempoOperations.h"
// Exercise real shared project state, selection, optional workspace panels and save.
- (int)workspaceRegression:(const char*)file{
    [self applicationDidFinishLaunching:nil];NSData*d=[NSData dataWithContentsOfFile:[NSString stringWithUTF8String:file]];if(!d.length)return 3;
    // Check resources and geometry, including the minimum supported toolbar width.
    if(!self.brandLogo.image.isValid||![NSBundle.mainBundle URLForResource:@"CiapoIcon" withExtension:@"icns"])return 17;
    NSView*toolbar=self.brandLogo.superview;NSSize originalToolbar=toolbar.frame.size;
    [toolbar setFrameSize:NSMakeSize(1220,originalToolbar.height)];
    if(NSMaxX(self.brandLogo.frame)>NSWidth(toolbar.bounds)||NSMinX(self.brandLogo.frame)<1115)return 18;
    for(NSView*v in toolbar.subviews)if(v!=self.brandLogo&&!v.hidden&&NSIntersectsRect(v.frame,self.brandLogo.frame))return 19;
    [toolbar setFrameSize:originalToolbar];fprintf(stdout,"Brand: approved logo loaded, minimum-width toolbar clear, application icon bundled.\n");
    WorkspaceBody*split=self.workspaceSplit;if(split.subviews.count!=5)return 13;
    // CI may have a small virtual screen: exercise the exact divider callbacks in
    // a known workspace size, then check both panes and minimum center width.
    [split setFrameSize:NSMakeSize(1340,NSHeight(split.frame))];[self resetWorkspaceWidths:nil];CGFloat initial=NSWidth(split.subviews[0].frame);
    self.leftDivider.moved(initial+45);fprintf(stdout,"Workspace left divider: %.0f -> %.0f, center %.0f.\n",initial,NSWidth(split.subviews[0].frame),NSWidth(split.subviews[1].frame));
    if(NSWidth(split.subviews[0].frame)<initial+20||NSWidth(split.subviews[1].frame)<609)return 14;
    [self resetWorkspaceWidths:nil];CGFloat oldRight=NSWidth(split.subviews[2].frame);self.rightDivider.moved(NSMinX(self.rightDivider.frame)-45);
    fprintf(stdout,"Workspace right divider: %.0f -> %.0f, center %.0f.\n",oldRight,NSWidth(split.subviews[2].frame),NSWidth(split.subviews[1].frame));
    if(NSWidth(split.subviews[2].frame)<oldRight+20||NSWidth(split.subviews[1].frame)<609)return 15;
    [self resetWorkspaceWidths:nil];fprintf(stdout,"Workspace: both horizontal dividers resize panes with usable content widths.\n");
    auto bytes=(const uint8_t*)d.bytes;working=read(Bytes(bytes,bytes+d.length));original=working;loaded=YES;self.sourceURL=[NSURL fileURLWithPath:[NSString stringWithUTF8String:file]];[self refreshTracks:-1];[self ensureStrips];[self rebuildGraph];if(!sequenceValid||visibleTracks.size()<2)return 4;
    NSInteger i=visibleTracks.front();
    // Track selection is shared by the table and canvas, including arbitrary
    // control-click choices and a swept rectangle across every lane.
    Canvas*arr=self.mainCanvas;size_t last=visibleTracks.back();CGFloat firstY=32+[arr rowHeight:i count:visibleTracks.size()]/2,lastY=32;
    for(size_t idx:visibleTracks){CGFloat h=[arr rowHeight:idx count:visibleTracks.size()];lastY+=idx==last?h/2:h;}
    if(![arr arrangementMouseDownAt:NSMakePoint(15,firstY) clicks:1 modifiers:0]||![arr arrangementMouseUp])return 81;
    if(![arr arrangementMouseDownAt:NSMakePoint(15,lastY) clicks:1 modifiers:NSEventModifierFlagControl]||![arr arrangementMouseUp]||arrangementSelected.size()!=2||self.table.selectedRowIndexes.count!=2)return 82;
    if(![arr arrangementMouseDownAt:NSMakePoint(15,firstY) clicks:1 modifiers:0]||![arr arrangementMouseDraggedAt:NSMakePoint(180,lastY)]||![arr arrangementMouseUp]||arrangementSelected.size()!=visibleTracks.size()||self.table.selectedRowIndexes.count!=visibleTracks.size()||[arr hasRange])return 83;
    [self selectTrackIndex:i];fprintf(stdout,"Arrangement: control-click disjoint tracks, cross-lane rectangle and synchronized sidebar selection passed.\n");
    // The table and arrangement use exactly one authoritative row-height map.
    self.mainCanvas.track=i;[self.mainCanvas resizeSelected:40];CGFloat expected=[self.mainCanvas rowHeight:i count:visibleTracks.size()];
    if(fabs([self tableView:self.table heightOfRow:0]-expected)>.1||fabs(NSHeight([self.table rectOfRow:0])-expected)>.5)return 48;
    [self.mainCanvas resizeSelected:-160];if(fabs([self tableView:self.table heightOfRow:0]-44)>.1)return 49;[self.mainCanvas resizeSelected:64];
    fprintf(stdout,"Track rows: timeline and track list share exact heights, including compact minimum.\n");
    [self reorderTrack:i insertion:visibleTracks.size()];if(visibleTracks.back()!=(size_t)i||[self selectedTrack]!=i)return 5;
    [self rebuildSequence];auto sorted=visibleTracks;std::sort(sorted.begin(),sorted.end());NSInteger offset=self.sequence.tracks.count==sorted.size()+1?1:0;for(size_t j=0;j<sorted.size();j++)if(self.strips[@(sorted[j])].instrument&&self.sequence.tracks[j+offset].destinationAudioUnit!=self.strips[@(sorted[j])].instrument)return 6;
    self.trackIcons[@(i)]=@"🎹";[self showRegionEditor:i start:0 end:2];if(!self.editorWindow||self.canvas!=self.editorCanvas||self.mainCanvas==self.canvas)return 7;
    auto old=working.tracks[i].notes();if(old.empty())return 8;
    // Drive the same pointer handlers as a real mouse, with the actual shared Studio model.
    Canvas*cv=self.editorCanvas;NSMutableArray<NSArray*>*auditions=[NSMutableArray array];
    auto realAudition=cv.auditionNote;cv.auditionNote=^(NSInteger idx,int p,int c,int v,BOOL on){[auditions addObject:@[@(idx),@(p),@(c),@(v),@(on)]];};
    int pitch=old[0].pitch;double at=ceil((double)working.end()/working.ppq)+1;Tick start=ciapo::edit::pianoTick(working.ppq,at,.25,true);
    cv.zoom=8;cv.originBeat=std::max(0.,at-[cv span]*.65);cv.pianoGrid=.25;
    Note target={0,0,start,start+working.ppq/4,pitch,90,ciapo::edit::noteChannel(working.tracks[i])};
    NSRect rect=[cv pianoRect:target];CGFloat y=NSMidY(rect);
    if(![cv pianoMouseDownAt:NSMakePoint(10,y) clicks:1 modifiers:0]||![cv pianoMouseUp]||auditions.count!=2||[auditions[0][0] integerValue]!=i||[auditions[0][1] intValue]!=pitch||![auditions[0][4] boolValue]||[auditions[1][4] boolValue])return 26;
    if(![cv pianoMouseDownAt:NSMakePoint(NSMinX(rect)+.1,y) clicks:2 modifiers:0]||![cv pianoMouseUp])return 27;
    auto afterAdd=working.tracks[i].notes();if(afterAdd.size()!=old.size()+1)return 28;
    Note placed=afterAdd.back();if(placed.pitch!=pitch||placed.start!=start)return 29;
    NSRect added=[cv pianoRect:placed];NSPoint down=NSMakePoint(NSMidX(added),NSMidY(added));
    int delta=pitch<127?1:-1;CGFloat dy=-delta*[cv pianoSY],dx=[cv scale]*.1875;
    if(![cv pianoMouseDownAt:down clicks:1 modifiers:0]||![cv pianoMouseDraggedAt:NSMakePoint(down.x+dx,down.y+dy) modifiers:NSEventModifierFlagOption]||![cv pianoMouseUp])return 30;
    auto afterMove=working.tracks[i].notes();Note moved=afterMove.back();
    fprintf(stdout,"Piano drag: tick %lld -> %lld, pitch %d -> %d.\n",(long long)placed.start,(long long)moved.start,placed.pitch,moved.pitch);
    if(afterMove.size()!=afterAdd.size()||moved.pitch!=pitch+delta||llabs(moved.start-placed.start-llround(.1875*working.ppq))>1||moved.end-moved.start!=placed.end-placed.start)return 31;
    if(![cv hasSelectedPianoNote]||![cv deleteSelectedPianoNote]||working.tracks[i].notes().size()!=old.size())return 32;
    [self undoEdit:nil];if(working.tracks[i].notes().size()!=afterMove.size()||!ciapo::edit::sameNote(working.tracks[i].notes().back(),moved)||self.canvas!=cv)return 33;
    [self undoEdit:nil];if(!ciapo::edit::sameNote(working.tracks[i].notes().back(),placed))return 34;
    [self undoEdit:nil];if(working.tracks[i].notes().size()!=old.size()||!ciapo::edit::sameNote(working.tracks[i].notes()[0],old[0]))return 35;
    // Explicit non-contiguous selection, batch velocity and resize are model edits.
    Note first=target;first.pitch=pitch;first.start=start;first.end=start+working.ppq/4;
    Note other=first;other.pitch=pitch<126?pitch+2:pitch-2;other.start+=working.ppq/2;other.end+=working.ppq/2;
    if(![cv applyPianoNotes:std::vector<size_t>{} replacing:(std::vector<Note>{first,other})])return 50;
    [cv clearPianoSelection];NSRect rr1=[cv pianoRect:first],rr2=[cv pianoRect:other];
    if(![cv pianoMouseDownAt:NSMakePoint(NSMidX(rr1),NSMidY(rr1)) clicks:1 modifiers:0]||![cv pianoMouseUp])return 51;
    [cv pianoMouseDownAt:NSMakePoint(NSMidX(rr2),NSMidY(rr2)) clicks:1 modifiers:NSEventModifierFlagCommand];
    auto selected=[cv selectedPianoIndices];if(selected.size()!=2)return 52;
    auto all=working.tracks[i].notes();std::vector<Note> dyn;for(auto ix:selected){auto n=all[ix];n.velocity=57;dyn.push_back(n);}
    if(![cv applyPianoNotes:selected replacing:dyn])return 53;for(auto ix:([cv selectedPianoIndices]))if(working.tracks[i].notes()[ix].velocity!=57)return 54;
    [self undoEdit:nil];[self undoEdit:nil];if(working.tracks[i].notes().size()!=old.size())return 55;
    fprintf(stdout,"Piano: disjoint command-click selection and atomic velocity edit/undo passed.\n");
    // Velocity heads audition the actual note and never change data merely on click.
    if(![cv applyPianoNotes:std::vector<size_t>{} replacing:(std::vector<Note>{first,other})])return 66;
    [cv clearPianoSelection];[auditions removeAllObjects];NSPoint head=NSMakePoint([cv xBeat:(double)first.start/working.ppq],[cv velocityY:first.velocity]);
    if(![cv pianoMouseDownAt:head clicks:1 modifiers:0]||auditions.count!=1||[auditions[0][1] intValue]!=first.pitch||[auditions[0][2] intValue]!=first.channel||[auditions[0][3] intValue]!=first.velocity||![auditions[0][4] boolValue])return 67;
    if(![cv pianoMouseUp])return 68;[cv cancelPianoInteraction];if(auditions.count!=2||[auditions[1][4] boolValue])return 69;
    auto stable=working.tracks[i].notes();if(stable.size()!=old.size()+2||stable[stable.size()-2].velocity!=first.velocity)return 70;
    // One fast diagonal drag must paint both notes, not just its end points.
    NSPoint va=NSMakePoint([cv xBeat:(double)first.start/working.ppq],[cv velocityY:32]),vb=NSMakePoint([cv xBeat:(double)other.start/working.ppq],[cv velocityY:112]);
    if(![cv pianoMouseDownAt:va clicks:1 modifiers:0]||![cv pianoMouseDraggedAt:vb modifiers:0]||![cv pianoMouseUp])return 71;
    [cv cancelPianoInteraction];auto painted=working.tracks[i].notes();if(painted.size()!=stable.size()||abs(painted[painted.size()-2].velocity-32)>1||abs(painted.back().velocity-112)>1)return 72;
    for(size_t j=0;j<old.size();j++)if(!ciapo::edit::sameNote(painted[j],stable[j]))return 73;
    [self undoEdit:nil];if(working.tracks[i].notes().back().velocity!=other.velocity)return 74;
    // A continuous scissors gesture crosses both notes; crossing again must not
    // slice the same source twice. The single undo restores both notes.
    cv.scissors=YES;NSRect sa=[cv pianoRect:first],sb=[cv pianoRect:other];
    NSPoint pa=NSMakePoint(NSMidX(sa),NSMidY(sa)),pb=NSMakePoint(NSMidX(sb),NSMidY(sb));
    if(![cv pianoMouseDownAt:pa clicks:1 modifiers:NSEventModifierFlagOption]||![cv pianoMouseDraggedAt:pb modifiers:NSEventModifierFlagOption]||![cv pianoMouseDraggedAt:pa modifiers:NSEventModifierFlagOption]||![cv pianoMouseUp])return 75;
    cv.scissors=NO;auto fragments=working.tracks[i].notes();if(fragments.size()!=stable.size()+2)return 76;
    for(size_t j=0;j<old.size();j++)if(!ciapo::edit::sameNote(fragments[j],stable[j]))return 77;
    [self undoEdit:nil];if(working.tracks[i].notes().size()!=stable.size())return 78;[self undoEdit:nil];if(working.tracks[i].notes().size()!=old.size())return 79;
    fprintf(stdout,"Piano: real note audition from velocity head, interpolated curve, multi-note scissors stroke and undo passed.\n");
    cv.auditionNote=realAudition;fprintf(stdout,"Piano UI: keyboard note-on/off, double-click insertion, free drag in time and pitch, delete and undo passed.\n");
[self rememberEdit];working=ciapo::edit::transpose(working,1,i);[self undoEdit:nil];if([self selectedTrack]!=i||self.canvas!=self.editorCanvas||working.tracks[i].notes()[0].pitch!=old[0].pitch)return 9;
    working=ciapo::edit::transpose(working,2,i);
    if(![self editPianoTrack:i note:-1 start:start duration:working.ppq/4 pitch:pitch velocity:90 channel:target.channel remove:NO])return 36;

    [self toggleMixer:nil];if(!self.mixerWindow||self.mixerCards.count!=visibleTracks.size()+1)return 10;
    for(NSView*card in self.mixerCards.allValues)for(NSView*v in card.subviews)if([v isKindOfClass:NSSlider.class]||[v isKindOfClass:CiapoMeter.class])if(NSWidth(v.frame)<=NSHeight(v.frame)||!NSContainsRect(card.bounds,v.frame))return 80;
    fprintf(stdout,"Mixer: master and channels use horizontal sliders and compact stereo meters.\n");
    NSURL*url=mediaTemp(@"ciapo");if(![self saveProjectTo:url]||self.editorWindow||self.canvas!=self.mainCanvas||[self selectedTrack]!=i)return 11;
    Midi a,b;NSDictionary*record=decodeProject([NSData dataWithContentsOfURL:url],a,b);[[NSFileManager defaultManager]removeItemAtURL:url error:NULL];
    if(!ciapo::edit::sameNote(b.tracks[i].notes().back(),working.tracks[i].notes().back())||b.tracks[i].notes()[0].pitch!=working.tracks[i].notes()[0].pitch||[[record[@"trackOrder"] lastObject] integerValue]!=i||![record[@"icons"][@(i).stringValue] isEqual:@"🎹"])return 12;
    [self toggleMixer:nil];
    // End-to-end audio import into a mixed project and into a fresh audio-only project.
    NSError*audioError=nil;NSURL*wave=mediaTemp(@"wav");AVAudioFormat*mono=[[AVAudioFormat alloc]initStandardFormatWithSampleRate:48000 channels:1];
    AVAudioFile*fileOut=[[AVAudioFile alloc]initForWriting:wave settings:mono.settings commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:&audioError];
    if(!fileOut)return 37;AVAudioPCMBuffer*tone=[[AVAudioPCMBuffer alloc]initWithPCMFormat:mono frameCapacity:48000];tone.frameLength=48000;
    for(AVAudioFrameCount f=0;f<tone.frameLength;f++)tone.floatChannelData[0][f]=.35f*sin(2*M_PI*330*f/48000.);
    if(![fileOut writeFromBuffer:tone error:&audioError])return 38;fileOut=nil;
    NSUInteger priorMIDI=self.sequence.tracks.count;[self importDroppedAudio:@[wave] beat:1 track:-1];if(!sequenceValid||self.clips.count!=1||self.sequence.tracks.count!=priorMIDI||!self.clips[@([self selectedTrack])])return 39;
    // Exercise the new offline writer on actual MIDI destinations; mute the imported audio
    // so the resulting file cannot pass merely because its waveform is audible.
    NSInteger clipIndex=[self selectedTrack];working.tracks[clipIndex].muted=YES;self.clickEnabled=YES;
    NSURL*midiBounce=mediaTemp(@"wav");if(![self beginOfflineBounce:midiBounce format:0])return 56;
    for(int tries=0;self.offlineBounce&&tries<3000;tries++)[self pumpOfflineBounce:nil];
    if(self.offlineBounce||self.engine.isInManualRenderingMode||!sequenceValid)return 57;
    AVAudioFile*mf=[[AVAudioFile alloc]initForReading:midiBounce error:&audioError];if(!mf||mf.length<10000)return 58;
    AVAudioPCMBuffer*mb=[[AVAudioPCMBuffer alloc]initWithPCMFormat:mf.processingFormat frameCapacity:4096];double midiPeak=0;
    while(mf.framePosition<mf.length){if(![mf readIntoBuffer:mb error:&audioError]||!mb.frameLength)return 59;for(AVAudioFrameCount f=0;f<mb.frameLength;f++)midiPeak=std::max(midiPeak,(double)fabsf(mb.floatChannelData[0][f]));}
    if(midiPeak<.002)return 60;mf=nil;[[NSFileManager defaultManager]removeItemAtURL:midiBounce error:NULL];self.clickEnabled=NO;
    fprintf(stdout,"Offline MIDI bounce: PCM peak %.6f; live graph restored.\n",midiPeak);
    // Explicit isolated export overrides monitoring mute/solo without mutating them.
    size_t midiIndex=visibleTracks.front();self.strips[@(midiIndex)].solo=YES;working.tracks[clipIndex].muted=YES;
    NSURL*testParent=mediaTemp(@"stems");if(![NSFileManager.defaultManager createDirectoryAtURL:testParent withIntermediateDirectories:NO attributes:nil error:&audioError])return 84;
    OfflineStemBatch*batch=[self prepareStemBatch:std::vector<size_t>{(size_t)clipIndex,midiIndex} format:0 directory:testParent];if(!batch)return 85;self.stemBatch=batch;NSURL*resultFolder=batch.finalURL;
    if(![self startNextStem])return 86;
    for(int tries=0;self.offlineBounce&&tries<6000;tries++)[self pumpOfflineBounce:nil];
    if(self.offlineBounce||self.stemBatch||!working.tracks[clipIndex].muted||!self.strips[@(midiIndex)].solo)return 87;
    NSArray<NSURL*>*stems=[NSFileManager.defaultManager contentsOfDirectoryAtURL:resultFolder includingPropertiesForKeys:nil options:0 error:&audioError];if(stems.count!=2)return 88;
    AVAudioFramePosition length=-1;for(NSURL*u in stems){AVAudioFile*f=[[AVAudioFile alloc]initForReading:u error:&audioError];if(!f||f.length<10000||(length>=0&&length!=f.length))return 89;length=f.length;
        AVAudioPCMBuffer*b=[[AVAudioPCMBuffer alloc]initWithPCMFormat:f.processingFormat frameCapacity:4096];double pk=0;while(f.framePosition<f.length){if(![f readIntoBuffer:b error:&audioError]||!b.frameLength)return 90;for(AVAudioFrameCount j=0;j<b.frameLength;j++)pk=std::max(pk,(double)fabsf(b.floatChannelData[0][j]));}if(pk<.002)return 91;
    }
    [NSFileManager.defaultManager removeItemAtURL:testParent error:NULL];self.strips[@(midiIndex)].solo=NO;fprintf(stdout,"Stem export: isolated channels, equal frame lengths, mute/solo restored.\n");
    [self newEngine];loaded=NO;[self importDroppedAudio:@[wave] beat:0 track:-1];[[NSFileManager defaultManager]removeItemAtURL:wave error:NULL];
    if(!sequenceValid||self.sequence||self.clips.count!=1||!self.playButton.enabled)return 40;
    double rate=[self.engine.mainMixerNode outputFormatForBus:0].sampleRate;AVAudioFormat*fmt=[[AVAudioFormat alloc]initStandardFormatWithSampleRate:rate>0?rate:44100 channels:2];
    if(![self.engine enableManualRenderingMode:AVAudioEngineManualRenderingModeOffline format:fmt maximumFrameCount:1024 error:&audioError]){fprintf(stderr,"Audio-only test: %s\n",audioError.localizedDescription.UTF8String);return 41;}
    [self toggle:nil];if(!transportRunning)return 42;
    AVAudioPCMBuffer*pcm=[[AVAudioPCMBuffer alloc]initWithPCMFormat:fmt frameCapacity:1024];double peak=0;
    for(int k=0;k<12;k++){if([self.engine renderOffline:1024 toBuffer:pcm error:&audioError]!=AVAudioEngineManualRenderingStatusSuccess)return 43;for(AVAudioFrameCount f=0;f<pcm.frameLength;f++)peak=std::max(peak,(double)fabsf(pcm.floatChannelData[0][f]));}
    fprintf(stdout,"Audio import: mixed lanes retained MIDI destinations, isolated audio-only drag/play PCM peak %.6f.\n",peak);if(peak<.01)return 44;
    [self pause];cursor=0;working.tracks[[self selectedTrack]].muted=YES;[self applyMix];self.clickEnabled=YES;[self startPlayback];if(!transportRunning)return 45;double clickPeak=0;for(int k=0;k<8;k++){if([self.engine renderOffline:1024 toBuffer:pcm error:&audioError]!=AVAudioEngineManualRenderingStatusSuccess)return 46;for(AVAudioFrameCount f=0;f<pcm.frameLength;f++)clickPeak=std::max(clickPeak,(double)fabsf(pcm.floatChannelData[0][f]));}if(clickPeak<.015)return 47;[self pause];self.clickEnabled=NO;fprintf(stdout,"Metronome: audible independent click on muted audio track %.6f.\n",clickPeak);
    [self.engine stop];[self.engine disableManualRenderingMode];working.tracks[[self selectedTrack]].muted=NO;
    for(NSInteger choice=0;choice<4;choice++){
        NSURL*out=mediaTemp(choice==2?@"aiff":choice==3?@"m4a":@"wav");if(![self beginOfflineBounce:out format:choice])return 61;
        for(int tries=0;self.offlineBounce&&tries<3000;tries++)[self pumpOfflineBounce:nil];
        if(self.offlineBounce||self.engine.isInManualRenderingMode||!sequenceValid)return 62;
        AVAudioFile*f=[[AVAudioFile alloc]initForReading:out error:&audioError];if(!f||f.length<10000||f.processingFormat.channelCount!=2)return 63;
        AVAudioPCMBuffer*bb=[[AVAudioPCMBuffer alloc]initWithPCMFormat:f.processingFormat frameCapacity:4096];double pk=0;while(f.framePosition<f.length){if(![f readIntoBuffer:bb error:&audioError]||!bb.frameLength)return 64;for(AVAudioFrameCount frame=0;frame<bb.frameLength;frame++)pk=std::max(pk,(double)fabsf(bb.floatChannelData[0][frame]));}if(pk<.01)return 65;
        fprintf(stdout,"Offline format %ld: %lld frames, stereo PCM peak %.6f.\n",(long)choice,(long long)f.length,pk);f=nil;[[NSFileManager defaultManager]removeItemAtURL:out error:NULL];
    }
    [self.timer invalidate];[self.engine stop];[self.window orderOut:nil];fprintf(stdout,"Workspace: reordered tracks with stable MIDI destinations, editor and mixer sharing model, undo selection, save/return and icon/order persistence passed.\n");return 0;
}
- (void)windowDidResignKey:(NSNotification*)n{if(n.object==self.window||n.object==self.editorWindow){[self.canvas cancelPianoInteraction];[self stopPianoPreview];}}
- (BOOL)windowShouldClose:(NSWindow*)sender{return sender!=self.window?YES:[self confirmReplace];}
- (void)windowDidResize:(NSNotification*)n{if(n.object==self.mixerWindow)[self refreshMixerPanel];}
- (void)windowWillClose:(NSNotification*)n{if(n.object==self.editorWindow)[self didCloseRegionEditor];else if(n.object==self.mixerWindow){[self removeMixerTaps];self.mixerWindow=nil;self.mixerCards=nil;self.mixerScroll=nil;self.mixerSignature=nil;}}
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)sender{(void)sender;return self.window.isVisible&&![self confirmReplace]?NSTerminateCancel:NSTerminateNow;}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)app{(void)app;return YES;}
- (void)applicationWillTerminate:(NSNotification*)n{(void)n;[self.timer invalidate];if(recording)[self.recorder stop];if(self.offlineBounce)[self finishOfflineBounce:NO reason:@"Esportazione annullata"];if(self.capture)[self finishBounce:NO];[self.transcriptionSession invalidateAndCancel];[self.speechTask cancel];if(self.eventMonitor)[NSEvent removeMonitor:self.eventMonitor];[self pause];[self removeMixerTaps];[self.engine stop];[self closeEditors];}
@end

// Run on a real macOS CI machine without opening a GUI or starting hardware.
static int audioSelfTest(const char *file){@autoreleasepool{@try{
    NSData*d=[NSData dataWithContentsOfFile:[NSString stringWithUTF8String:file]];if(!d.length)return 3;auto p=(const uint8_t*)d.bytes;Midi m=read(Bytes(p,p+d.length));Midi norm=sequencerMidi(m);
    AVAudioEngine*e=[AVAudioEngine new];AVAudioSequencer*seq=[[AVAudioSequencer alloc]initWithAudioEngine:e];NSError*err=nil;if(![seq loadFromData:dataFor(norm) options:AVMusicSequenceLoadSMF_PreserveTracks error:&err]){fprintf(stderr,"MIDI import: %s\n",err.localizedDescription.UTF8String);return 4;}
    NSUInteger want=norm.tracks.size()-1,n=seq.tracks.count;fprintf(stdout,"AVAudioSequencer: %lu tracks from %lu musical tracks\n",(unsigned long)n,(unsigned long)want);if(n!=want&&n!=want+1)return 5;
    NSMutableArray<ChannelStrip*>*strips=[NSMutableArray array];for(NSUInteger i=0;i<want;i++){ChannelStrip*s=[ChannelStrip new];s.instrument=defaultInstrument();if(!s.instrument||!s.compressor)return 6;[strips addObject:s];double rate=[e.mainMixerNode outputFormatForBus:0].sampleRate;connectStrip(e,s,s.instrument,[[AVAudioFormat alloc]initStandardFormatWithSampleRate:rate>0?rate:44100 channels:2]);seq.tracks[i+(n==want+1?1:0)].destinationAudioUnit=s.instrument;s.pan=i?.5:-.5;s.low=3;s.compOn=YES;[s apply:YES];if(fabs(s.mixer.pan-s.pan)>.01||fabs(s.eq.bands[0].gain-3)>.01||!setParam(s.compressor,kDynamicsProcessorParam_Threshold,-18))return 7;}
    if(want>1&&seq.tracks[n-1].destinationAudioUnit==seq.tracks[n-2].destinationAudioUnit)return 8;fprintf(stdout,"Audio graph: independent instruments, channel mixers, EQ, compressor and MIDI destinations passed.\n");return 0;
}@catch(NSException*x){fprintf(stderr,"Audio graph: %s\n",x.reason.UTF8String);return 9;}}}
static int scoreSelfTest(const char *file,const char *folder){@autoreleasepool{
    @try{[NSApplication sharedApplication];NSData*d=[NSData dataWithContentsOfFile:[NSString stringWithUTF8String:file]];if(!d.length)return 3;auto ptr=(const uint8_t*)d.bytes;Midi midi=read(Bytes(ptr,ptr+d.length));Part p=makePart(midi,1,1,2);auto chart=chordChart(midi,2);if(p.staves!=2||chart.empty())return 4;
        NotationView*v=[[NotationView alloc]initWithFrame:NSMakeRect(0,0,PAGE_W,PAGE_H)];v.songTitle=@"Ciapò · Prova di notazione";v.part=&p;v.chart=&chart;v.chordEdits=[NSMutableDictionary dictionary];v.lyrics=[NSMutableDictionary dictionaryWithDictionary:@{@0:@"Un frammento di luce",@1:@"Ritorna piano nella sera"}];v.beat=-100;v.printMode=YES;
        NSString*dir=[NSString stringWithUTF8String:folder];NSData*score=[v pdfData];PDFDocument*pdf=[[PDFDocument alloc]initWithData:score];if(!score.length||pdf.pageCount!=[v pageCount])return 5;if(![score writeToFile:[dir stringByAppendingPathComponent:@"Score-preview.pdf"] atomically:YES])return 6;
        v.lead=YES;v.songTitle=@"Ciapò · Prova di accordi e testo";NSData*lead=[v pdfData];PDFDocument*ld=[[PDFDocument alloc]initWithData:lead];if(!lead.length||ld.pageCount!=[v pageCount])return 7;if(![lead writeToFile:[dir stringByAppendingPathComponent:@"Accordi-preview.pdf"] atomically:YES])return 8;fprintf(stdout,"Score PDF: %lu page(s); chord/lyrics PDF: %lu page(s).\n",(unsigned long)pdf.pageCount,(unsigned long)ld.pageCount);
        Midi dense;dense.tracks.resize(2);dense.tracks[0].events={{0,0xff,0x59,{254,0}},{0,0xff,0x58,{4,2,24,8}}};dense.tracks[1].events.push_back({0,0xff,3,{'P','i','a','n','o'}});for(int bar=0;bar<4;bar++)for(int j=0;j<8;j++){Tick start=(bar*8+j)*240;int pitch=64+(j%5);dense.tracks[1].events.push_back({start,0x90,0,{(uint8_t)pitch,90}});dense.tracks[1].events.push_back({start+230+(j%2)*14,0x80,0,{(uint8_t)pitch,0}});if(j%2==0){for(int note:{48+bar,55+bar,60+bar}){dense.tracks[1].events.push_back({start,0x90,0,{(uint8_t)note,80}});dense.tracks[1].events.push_back({start+470+(note%3)*7,0x80,0,{(uint8_t)note,0}});}}}ciapo::edit::sortEvents(dense.tracks[1]);
        Part dpart=makePart(dense,1,1,2,"Pianoforte",true);v.lead=NO;v.part=&dpart;v.songTitle=@"Ciapò · Studio per pianoforte";v.page=0;v.printMode=YES;NSData*dp=[v pdfData];if(!dp.length||![dp writeToFile:[dir stringByAppendingPathComponent:@"Score-denso.pdf"] atomically:YES])return 10;
        Canvas*cv=[[Canvas alloc]initWithFrame:NSMakeRect(0,0,842,390)];cv.midi=&dense;cv.track=1;cv.overview=YES;cv.heights[@1]=@220;cv.selectionTrack=1;cv.selectionStart=2;cv.selectionEnd=6;cv.beat=2;NSData*ap=[cv dataWithPDFInsideRect:cv.bounds];if(!ap.length||![ap writeToFile:[dir stringByAppendingPathComponent:@"Arrangement-preview.pdf"] atomically:YES])return 11;
        fprintf(stdout,"Score engraving and arrangement PDF previews rendered.\n");return 0;
    }@catch(NSException*x){fprintf(stderr,"Score PDF: %s\n",x.reason.UTF8String);return 9;}
}}
static int projectSelfTest(const char *file){@autoreleasepool{@try{try{
    NSData*data=[NSData dataWithContentsOfFile:[NSString stringWithUTF8String:file]];if(!data.length)return 3;auto p=(const uint8_t*)data.bytes;Midi original=read(Bytes(p,p+data.length)),working=ciapo::edit::transpose(original,2);ChannelStrip*s=[ChannelStrip new];s.instrument=defaultInstrument();s.gainDB=-9;s.pan=.3;s.low=4;s.compOn=YES;AVAudioUnitEQ*slot=[[AVAudioUnitEQ alloc]initWithNumberOfBands:1];[s.fx addObject:slot];[s.fxEnabled addObject:@NO];working.tracks[1].route=2;working.tracks[1].muted=true;NSError*e=nil;
    NSDictionary*state=@{@"strips":@{@"1":stripRecord(s,working.tracks[1])},@"lyrics":encodeLines(@{@0:@"Testo",@2:@"Seconda riga"}),@"chords":encodeLines(@{@0:@"Domaj7"})};
    NSData*encoded=encodeProject(original,working,state,&e);if(!encoded.length){fprintf(stderr,"Encode: %s\n",e.localizedDescription.UTF8String);return 4;}Midi a,b;NSDictionary*decoded=decodeProject(encoded,a,b);ChannelStrip*t=[ChannelStrip new];applyStripRecord(t,b.tracks[1],decoded[@"strips"][@"1"]);if(a.tracks[1].notes()[0].pitch!=original.tracks[1].notes()[0].pitch||b.tracks[1].notes()[0].pitch!=working.tracks[1].notes()[0].pitch||b.tracks[1].route!=2||!b.tracks[1].muted||fabs(t.pan-.3)>.001||t.gainDB!=-9||t.low!=4||!t.compOn)return 5;
    if([decoded[@"strips"][@"1"][@"fx"] count]!=1||[decoded[@"strips"][@"1"][@"fx"][0][@"enabled"] boolValue])return 9;
    if(![decodeLines(decoded[@"lyrics"])[@2] isEqual:@"Seconda riga"]||![decodeLines(decoded[@"chords"])[@0] isEqual:@"Domaj7"])return 6;fprintf(stdout,"Project roundtrip: original and edited MIDI, channel routing, mixer, AU metadata, chords and lyrics passed.\n");return 0;
}catch(const std::exception&e){fprintf(stderr,"Project: %s\n",e.what());return 7;}}@catch(NSException*x){fprintf(stderr,"Project: %s\n",x.reason.UTF8String);return 8;}}}
static int mediaSelfTest(){@autoreleasepool{@try{try{
    NSError*e=nil;NSURL*src=mediaTemp(@"wav");AVAudioFormat*mono=[[AVAudioFormat alloc]initStandardFormatWithSampleRate:48000 channels:1];AVAudioFile*file=[[AVAudioFile alloc]initForWriting:src settings:mono.settings commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:&e];if(!file){fprintf(stderr,"source: %s\n",e.localizedDescription.UTF8String);return 3;}
    AVAudioPCMBuffer*tone=[[AVAudioPCMBuffer alloc]initWithPCMFormat:mono frameCapacity:12000];tone.frameLength=12000;for(AVAudioFrameCount i=0;i<tone.frameLength;i++)tone.floatChannelData[0][i]=.3f*sin(2*M_PI*440*i/48000.);if(![file writeFromBuffer:tone error:&e])return 4;file=nil;
    AudioClip*c=[[AudioClip alloc]initWithManagedURL:src name:@"Test tone" start:.05 error:&e];if(!c){fprintf(stderr,"clip: %s\n",e.localizedDescription.UTF8String);return 5;}if(c.duration<.249||c.duration>.251||*std::max_element(c->peaks.begin(),c->peaks.end())<.2)return 6;
    if(c->channelPeaks[0]!=c->channelPeaks[1]||c->channelPeaks[0]!=c->peaks)return 24;
    NSURL*stereoURL=mediaTemp(@"wav");AVAudioFormat*stereoWaveFormat=[[AVAudioFormat alloc]initStandardFormatWithSampleRate:48000 channels:2];AVAudioFile*stereoOut=[[AVAudioFile alloc]initForWriting:stereoURL settings:stereoWaveFormat.settings commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:&e];if(!stereoOut)return 25;
    AVAudioPCMBuffer*stereoWave=[[AVAudioPCMBuffer alloc]initWithPCMFormat:stereoWaveFormat frameCapacity:12000];stereoWave.frameLength=12000;
    for(AVAudioFrameCount f=0;f<12000;f++){stereoWave.floatChannelData[0][f]=f<6000?.3f*sin(2*M_PI*330*f/48000.):0;stereoWave.floatChannelData[1][f]=f>=6000?.7f*sin(2*M_PI*660*f/48000.):0;}
    if(![stereoOut writeFromBuffer:stereoWave error:&e])return 26;stereoOut=nil;
    AudioClip*stereoClip=[[AudioClip alloc]initWithManagedURL:stereoURL name:@"Stereo test" start:0 error:&e];if(!stereoClip||stereoClip.file.processingFormat.channelCount!=2)return 27;
    auto&L=stereoClip->channelPeaks[0];auto&R=stereoClip->channelPeaks[1];
    if(L.size()!=R.size()||*std::max_element(L.begin(),L.begin()+L.size()/2)<.25||*std::max_element(L.begin()+L.size()/2,L.end())>.01||*std::max_element(R.begin(),R.begin()+R.size()/2)>.01||*std::max_element(R.begin()+R.size()/2,R.end())<.6)return 28;
    fprintf(stdout,"Stereo waveform: independent left/right peaks with different timing and amplitude; mono correctly duplicated.\n");
    NSURL*pulseURL=mediaTemp(@"wav");AVAudioFile*pulseFile=[[AVAudioFile alloc]initForWriting:pulseURL settings:mono.settings commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:&e];if(!pulseFile)return 29;AVAudioPCMBuffer*pulse=[[AVAudioPCMBuffer alloc]initWithPCMFormat:mono frameCapacity:24000];pulse.frameLength=24000;for(AVAudioFrameCount f=0;f<24000;f++)pulse.floatChannelData[0][f]=f<1200?.7f*sin(2*M_PI*180*f/48000.)*exp(-(double)f/400.):0;for(int k=0;k<24;k++)if(![pulseFile writeFromBuffer:pulse error:&e])return 30;pulseFile=nil;AudioClip*pulseClip=[[AudioClip alloc]initWithManagedURL:pulseURL name:@"Pulse test" start:0 error:&e];if(!pulseClip)return 31;auto beatEstimate=estimateAudioTempo(pulseClip,&e);fprintf(stdout,"Audio tempo: estimated %.2f BPM from synthetic 120 BPM WAV (strength %.3f).\n",beatEstimate.bpm,beatEstimate.strength);if(fabs(beatEstimate.bpm-120)>2)return 32;


    // Actual offline Time Pitch: precise duration, preserved tone frequency,
    // stereo/mono channels, and beat alignment of repeated pulses.
    ciapo::sync::Map linear{{{0,0},{1,1.25}}};e=nil;AudioClip*stretch=stretchedClip(c,linear,AUDIO_CAP,&e);
    if(!stretch){fprintf(stderr,"Stretch mono: %s\n",e.localizedDescription.UTF8String);return 35;}
    if(stretch.file.length!=15000||fabs(stretch.startSeconds-.0625)>.0001||fabs(stretch.duration-.3125)>.0001||stretch.file.processingFormat.channelCount!=1)return 36;
    AVAudioPCMBuffer*stretchedTone=[[AVAudioPCMBuffer alloc]initWithPCMFormat:stretch.file.processingFormat frameCapacity:15000];if(![stretch.file readIntoBuffer:stretchedTone error:&e])return 37;
    int crossings=0;double peak=0;float*data=stretchedTone.floatChannelData[0];for(int j=4001;j<12000;j++){if(data[j-1]<=0&&data[j]>0)crossings++;peak=std::max(peak,(double)fabsf(data[j]));}
    double hz=crossings*48000./7999.;fprintf(stdout,"Time stretch mono: %lld frames, frequency %.2f Hz, peak %.4f.\n",(long long)stretch.file.length,hz,peak);if(fabs(hz-440)>35||peak<.03)return 38;
    ciapo::sync::Map shortMap{{{0,0},{1,.8}}};AudioClip*shortened=stretchedClip(stereoClip,shortMap,AUDIO_CAP,&e);if(!shortened||shortened.file.length!=9600||shortened.file.processingFormat.channelCount!=2){fprintf(stderr,"Stretch stereo: %s\n",e.localizedDescription.UTF8String);return 39;}
    ciapo::sync::Map pulseMap{{{0,0},{1,1.1}}};AudioClip*pulseSync=stretchedClip(pulseClip,pulseMap,AUDIO_CAP,&e);if(!pulseSync||pulseSync.file.length!=633600){fprintf(stderr,"Stretch pulses: %s\n",e.localizedDescription.UTF8String);return 40;}
    AVAudioPCMBuffer*pulseResult=[[AVAudioPCMBuffer alloc]initWithPCMFormat:pulseSync.file.processingFormat frameCapacity:4096];double worst=0;
    for(int k=2;k<20;k++){int64_t expected=llround(k*.55*48000),from=expected-2048;pulseSync.file.framePosition=from;if(![pulseSync.file readIntoBuffer:pulseResult error:&e])return 41;
        float pk=0;int pos=0;for(AVAudioFrameCount f=0;f<pulseResult.frameLength;f++)if(fabsf(pulseResult.floatChannelData[0][f])>pk){pk=fabsf(pulseResult.floatChannelData[0][f]);pos=f;}if(pk<.03)return 42;worst=std::max(worst,fabs((from+pos-expected)/48000.));}
    fprintf(stdout,"Tempo sync: pulse alignment worst residual %.4f seconds.\n",worst);if(worst>.045)return 43;
    AVAudioEngine*engine=[AVAudioEngine new];ChannelStrip*s=[ChannelStrip new];s.gainDB=0;AVAudioFormat*stereo=[[AVAudioFormat alloc]initStandardFormatWithSampleRate:48000 channels:2];
    for(AVAudioNode*n in @[c.player,c.converter])[engine attachNode:n];[engine connect:c.player to:c.converter format:c.file.processingFormat];connectStrip(engine,s,c.converter,stereo);[s apply:YES];
    if(![engine enableManualRenderingMode:AVAudioEngineManualRenderingModeOffline format:stereo maximumFrameCount:1024 error:&e]||![engine startAndReturnError:&e]){fprintf(stderr,"engine: %s\n",e.localizedDescription.UTF8String);return 7;}
    [s apply:YES];if(!ciapo::region::splitAudio(c->regions,.175,48000))return 8;if(![c scheduleFrom:0 engineRate:48000])return 8;[c.player play];AVAudioPCMBuffer*b=[[AVAudioPCMBuffer alloc]initWithPCMFormat:engine.manualRenderingFormat frameCapacity:1024];
    NSURL*out=mediaTemp(@"wav");MixCapture*cap=[[MixCapture alloc]initWithURL:out format:engine.manualRenderingFormat duration:.42 error:&e];if(!cap){fprintf(stderr,"capture: %s\n",e.localizedDescription.UTF8String);return 9;}double early=0,late=0;int loops=0;
    while(cap->written.load()<cap.limit&&loops++<100){AVAudioFrameCount n=(AVAudioFrameCount)std::min<int64_t>(1024,cap.limit-cap->written.load());AVAudioEngineManualRenderingStatus status=[engine renderOffline:n toBuffer:b error:&e];if(status!=AVAudioEngineManualRenderingStatusSuccess){fprintf(stderr,"render: %ld %s\n",(long)status,e.localizedDescription.UTF8String);return 10;}int64_t start=cap->written.load();for(AVAudioFrameCount i=0;i<b.frameLength;i++){double v=fabs(b.floatChannelData[0][i]);if(start+i<1000)early=std::max(early,v);if(start+i>4800&&start+i<10000)late=std::max(late,v);}[cap consume:b];}
    [c.player stop];[engine stop];cap.file=nil;if(cap->failed.load()||cap->written.load()!=cap.limit||early>.02||late<.02){fprintf(stderr,"render levels: early %f late %f frames %lld\n",early,late,(long long)cap->written.load());return 11;}
    AVAudioFile*mix=[[AVAudioFile alloc]initForReading:out error:&e];if(!mix||mix.length!=cap.limit||mix.fileFormat.channelCount!=2){fprintf(stderr,"WAV validation failed\n");return 12;}mix=nil;[[NSFileManager defaultManager]removeItemAtURL:out error:NULL];
    Midi m;m.tracks.resize(2);m.tracks[0].events={{0,0xff,0x51,{7,161,32}}};m.tracks[1].events={{0,0xb0,0,{123,0}},{480,0xff,0x2f,{}}};NSData*project=encodeProject(m,m,@{@"strips":@{},@"audio":audioRecords(@{@1:c})},&e);Midi a,z;NSDictionary*decoded=decodeProject(project,a,z);auto restored=restoreAudio(decoded[@"audio"],z);AudioClip*copy=restored[@1];if(!copy||fabs(copy.startSeconds-.05)>.001||copy.file.length!=c.file.length||copy->regions.size()!=2)return 13;
    NSURL*voiceStereo=stereoVoiceFile(c.url,&e);if(!voiceStereo)return 16;AVAudioFile*stereoFile=[[AVAudioFile alloc]initForReading:voiceStereo error:&e];if(!stereoFile||stereoFile.processingFormat.channelCount!=2||stereoFile.length!=c.file.length)return 17;stereoFile=nil;if(![voiceStereo isEqual:c.url])[[NSFileManager defaultManager]removeItemAtURL:voiceStereo error:NULL];
    auto incoming=ciapo::region::copyAudio(c->regions,.05,.175,48000);AudioClip*merged=mergeAudioMedia(copy,c,incoming,.5,.125,AUDIO_CAP,&e);if(!merged||merged.file.processingFormat.channelCount!=2||merged->regions.size()!=3||fabs(merged.endSeconds-.625)>.002||copy->regions.size()!=2)return 18;
    NSURL*voiceAnalysis=voiceAnalysisFile(c.url,&e);if(!voiceAnalysis)return 19;AVAudioFile*voiceFile=[[AVAudioFile alloc]initForReading:voiceAnalysis error:&e];if(!voiceFile||voiceFile.processingFormat.channelCount!=1||fabs(voiceFile.processingFormat.sampleRate-16000)>.1||voiceFile.length<3800||voiceFile.length>4200)return 20;voiceFile=nil;[[NSFileManager defaultManager]removeItemAtURL:voiceAnalysis error:NULL];
    AVAudioFile*chunkSource=[[AVAudioFile alloc]initForReading:stereoURL commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:&e];NSURL*chunkURL=voiceAnalysisChunk(chunkSource,6000,6000,&e);if(!chunkURL)return 33;AVAudioFile*chunkFile=[[AVAudioFile alloc]initForReading:chunkURL error:&e];if(!chunkFile||chunkFile.processingFormat.channelCount!=1||fabs(chunkFile.processingFormat.sampleRate-16000)>.1||chunkFile.length<1800||chunkFile.length>2200)return 34;chunkFile=nil;[[NSFileManager defaultManager]removeItemAtURL:chunkURL error:NULL];
    Midi song;song.ppq=480;song.tracks.resize(2);song.tracks[0].events={{0,0xff,0x51,{7,161,32}}};song.tracks[1].events={{0,0xb0,0,{123,0}},{3840,0xff,0x2f,{}}};
    NSString*words=alignedVoiceText(@[@{@"text":@"Ciao",@"start":@0.1,@"end":@0.3},@{@"text":@"mondo",@"start":@2.1,@"end":@2.2}],song,nil,0);if(![words isEqual:@"Ciao\nmondo"])return 21;
    copy.startSeconds=2.1;NSString*shifted=alignedVoiceText(@[@{@"text":@"voce",@"start":@0.02,@"end":@0.1}],song,copy,0);if(![shifted isEqual:@"\nvoce"])return 22;
    fprintf(stdout,"Voice timing: source offset, word-to-measure alignment and 16 kHz audio preparation passed.\n");
    fprintf(stdout,"Stereo recording conversion and non-destructive cross-lane audio merge passed.\n");
    fprintf(stdout,"Audio media: decoded WAV, waveform, independent graph, delayed sample playback, rendered 24-bit WAV, embedded project audio roundtrip passed.\n");return 0;
}catch(const std::exception&ex){fprintf(stderr,"Audio media: %s\n",ex.what());return 14;}}@catch(NSException*x){fprintf(stderr,"Audio media: %s\n",x.reason.UTF8String);return 15;}}}
// Regression test measures rendered PCM, not simply GUI properties or AU setters.
static int pianoAudioSelfTest(){@autoreleasepool{@try{try{
    AVAudioEngine*e=[AVAudioEngine new];AVAudioFormat*fmt=[[AVAudioFormat alloc]initStandardFormatWithSampleRate:44100 channels:2];NSError*error=nil;
    ChannelStrip*a=[ChannelStrip new],*b=[ChannelStrip new];a.instrument=defaultInstrument();b.instrument=defaultInstrument();if(!a.instrument||!b.instrument)return 3;
    a.pan=-1;b.pan=1;a.gainDB=b.gainDB=0;connectStrip(e,a,a.instrument,fmt);connectStrip(e,b,b.instrument,fmt);[a apply:YES];[b apply:YES];
    if(![e enableManualRenderingMode:AVAudioEngineManualRenderingModeOffline format:fmt maximumFrameCount:1024 error:&error]||![e startAndReturnError:&error]){fprintf(stderr,"Preview engine: %s\n",error.localizedDescription.UTF8String);return 4;}
    AVAudioPCMBuffer*buf=[[AVAudioPCMBuffer alloc]initWithPCMFormat:fmt frameCapacity:1024];
    auto peak=[&](int blocks){std::pair<double,double>p={};for(int k=0;k<blocks;k++){NSError*renderError=nil;if([e renderOffline:1024 toBuffer:buf error:&renderError]!=AVAudioEngineManualRenderingStatusSuccess)throw std::runtime_error("Preview render failed");for(AVAudioFrameCount f=0;f<buf.frameLength;f++){p.first=std::max(p.first,(double)fabsf(buf.floatChannelData[0][f]));p.second=std::max(p.second,(double)fabsf(buf.floatChannelData[1][f]));}}return p;};
    if(!sendPianoMIDI(b.instrument,64,0,100,YES))return 5;auto tone=peak(24);fprintf(stdout,"Preview selected AU B: left %.6f right %.6f\n",tone.first,tone.second);
    if(tone.second<.001||tone.first>tone.second*.15)return 6;
    if(!sendPianoMIDI(b.instrument,64,0,0,NO))return 7;peak(128);auto tail=peak(16);fprintf(stdout,"Preview after Note Off: %.6f %.6f\n",tail.first,tail.second);
    if(tail.second>tone.second*.12+.0005)return 8;
    [e stop];return 0;
}catch(const std::exception&e){fprintf(stderr,"Preview: %s\n",e.what());return 10;}}@catch(NSException*x){fprintf(stderr,"Preview AU: %s\n",x.reason.UTF8String);return 9;}}}
static int mixerSelfTest(){@autoreleasepool{@try{
    AVAudioEngine*e=[AVAudioEngine new];AVAudioFormat*fmt=[[AVAudioFormat alloc]initStandardFormatWithSampleRate:48000 channels:2];NSError*err=nil;
    ChannelStrip*a=[ChannelStrip new],*b=[ChannelStrip new];
    if(!a.compressor||!b.compressor)return 3;
    a.gainDB=b.gainDB=-6;a.pan=-1;b.pan=1;a.eqOn=b.eqOn=NO;
    AVAudioUnitEQ*insert=[[AVAudioUnitEQ alloc]initWithNumberOfBands:1];insert.bands[0].bypass=YES;insert.globalGain=-12;a.insert=insert;a.insertOn=NO;AVAudioUnitEQ*fx1=[[AVAudioUnitEQ alloc]initWithNumberOfBands:1];fx1.bands[0].bypass=YES;fx1.globalGain=-6;AVAudioUnitEQ*fx2=[[AVAudioUnitEQ alloc]initWithNumberOfBands:1];fx2.bands[0].bypass=YES;fx2.globalGain=-6;[a.fx addObjectsFromArray:@[fx1,fx2]];[a.fxEnabled addObjectsFromArray:@[@NO,@NO]];
    AVAudioPlayerNode*pa=[AVAudioPlayerNode new],*pb=[AVAudioPlayerNode new];
    connectStrip(e,a,pa,fmt);connectStrip(e,b,pb,fmt);
    if(![e enableManualRenderingMode:AVAudioEngineManualRenderingModeOffline format:fmt maximumFrameCount:1024 error:&err]||![e startAndReturnError:&err]){fprintf(stderr,"Mixer engine: %s\n",err.localizedDescription.UTF8String);return 4;}
    if(![a applyEffects]||![b applyEffects])return 5;
    auto volume=[&](BOOL muteA,BOOL muteB,BOOL soloA,BOOL soloB){a.solo=soloA;b.solo=soloB;BOOL any=soloA||soloB;[a applyVolume:stripAudible(muteA,soloA,any)];[b applyVolume:stripAudible(muteB,soloB,any)];};
    volume(NO,NO,NO,NO);e.mainMixerNode.outputVolume=1;
    AVAudioPCMBuffer*ta=[[AVAudioPCMBuffer alloc]initWithPCMFormat:fmt frameCapacity:48000],*tb=[[AVAudioPCMBuffer alloc]initWithPCMFormat:fmt frameCapacity:48000];
    ta.frameLength=tb.frameLength=48000;
    for(int c=0;c<2;c++)for(int i=0;i<48000;i++){ta.floatChannelData[c][i]=.5f*sin(2*M_PI*80*i/48000.);tb.floatChannelData[c][i]=.35f*sin(2*M_PI*440*i/48000.);}
    [pa scheduleBuffer:ta atTime:nil options:AVAudioPlayerNodeBufferLoops completionHandler:nil];[pb scheduleBuffer:tb atTime:nil options:AVAudioPlayerNodeBufferLoops completionHandler:nil];[pa play];[pb play];
    AVAudioPCMBuffer*buf=[[AVAudioPCMBuffer alloc]initWithPCMFormat:fmt frameCapacity:1024];
    auto rms=[&](const char*stage)->std::pair<double,double>{double energy[2]={};size_t n=0;for(int k=0;k<24;k++){NSError*renderError=nil;auto status=[e renderOffline:1024 toBuffer:buf error:&renderError];if(status!=AVAudioEngineManualRenderingStatusSuccess)throw std::runtime_error("Offline render failed");if(k>=16){for(int c=0;c<2;c++)for(AVAudioFrameCount i=0;i<buf.frameLength;i++){double v=buf.floatChannelData[c][i];energy[c]+=v*v;}n+=buf.frameLength;}}std::pair<double,double>r={sqrt(energy[0]/n),sqrt(energy[1]/n)};fprintf(stdout,"%s: %.6f %.6f\n",stage,r.first,r.second);return r;};
    auto base=rms("Dry");if(base.first<.05||base.second<.05)return 6;
    auto close=[](double x,double y){return fabs(x-y)<std::max(.004,y*.12);};
    volume(NO,NO,YES,NO);auto solo=rms("Solo A");if(!close(solo.first,base.first)||solo.second>.0001)return 7;
    volume(NO,NO,NO,NO);auto back=rms("Solo off");if(!close(back.first,base.first)||!close(back.second,base.second))return 8;
    volume(NO,YES,YES,NO);volume(NO,YES,NO,NO);auto muted=rms("Solo off, B explicitly muted");if(!close(muted.first,base.first)||muted.second>.0001)return 9;
    volume(NO,NO,YES,YES);auto both=rms("Both soloed");if(!close(both.first,base.first)||!close(both.second,base.second))return 10;
    volume(NO,NO,NO,NO);a.insertOn=YES;if(![a applyEffects])return 11;auto wet=rms("Insert active");if(wet.first>base.first*.45||!close(wet.second,base.second))return 12;
    a.insertOn=NO;[a applyEffects];auto dry=rms("Insert bypass");if(!close(dry.first,base.first)||!close(dry.second,base.second))return 13;
    a.compOn=YES;a.threshold=-35;a.headroom=1;a.attack=.001;a.releaseTime=.05;if(![a applyEffects])return 14;auto comp=rms("Compressor active");if(comp.first>base.first*.8||!close(comp.second,base.second))return 15;
    a.compOn=NO;[a applyEffects];auto uncomp=rms("Compressor bypass");if(!close(uncomp.first,base.first)||!close(uncomp.second,base.second))return 16;
    a.eqOn=YES;a.low=-12;[a applyEffects];auto eq=rms("EQ active");if(eq.first>base.first*.8||!close(eq.second,base.second))return 17;
    a.eqOn=NO;[a applyEffects];auto noeq=rms("EQ bypass");if(!close(noeq.first,base.first)||!close(noeq.second,base.second))return 18;
    a.fxEnabled[0]=@YES;a.fxEnabled[1]=@YES;[a applyEffects];auto stacked=rms("Two serial FX");if(stacked.first>base.first*.45||!close(stacked.second,base.second))return 21;
    a.fxEnabled[0]=@NO;[a applyEffects];auto single=rms("One FX bypassed");if(single.first<stacked.first*1.6||single.first>base.first*.7)return 22;
    a.fxEnabled[1]=@NO;[a applyEffects];volume(NO,YES,NO,NO);a.pan=1;[a applyVolume:YES];auto panned=rms("Pan live to right");if(panned.first>.005||panned.second<.05)return 23;a.pan=-1;volume(NO,NO,NO,NO);
    a.gainDB=0;[a applyVolume:YES];auto unity=rms("Fader unity");a.gainDB=6;[a applyVolume:YES];auto boost=rms("Fader +6 dB");if(boost.first<unity.first*1.7||!close(boost.second,base.second))return 19;
    [pa stop];[pb stop];[e stop];fprintf(stdout,"Mixer rendered PCM: isolated live insert, compressor and EQ; independent mute/solo restoration and +6 dB gain passed.\n");return 0;
}@catch(NSException*x){fprintf(stderr,"Mixer: %s\n",x.reason.UTF8String);return 20;}}}
int main(int argc,const char*argv[]){if(argc==3&&std::string(argv[1])=="--workspace-self-test"){@autoreleasepool{@try{try{[NSApplication sharedApplication];Studio*s=[Studio new];return [s workspaceRegression:argv[2]];}catch(const std::exception&e){fprintf(stderr,"Workspace: %s\n",e.what());return 24;}}@catch(NSException*x){fprintf(stderr,"Workspace: %s\n",x.reason.UTF8String);return 25;}}}if(argc==2&&std::string(argv[1])=="--piano-audio-self-test")return pianoAudioSelfTest();if(argc==2&&std::string(argv[1])=="--mixer-self-test")return mixerSelfTest();if(argc==2&&std::string(argv[1])=="--media-self-test")return mediaSelfTest();if(argc==3&&std::string(argv[1])=="--project-self-test")return projectSelfTest(argv[2]);if(argc==3&&std::string(argv[1])=="--audio-self-test")return audioSelfTest(argv[2]);if(argc==4&&std::string(argv[1])=="--score-self-test")return scoreSelfTest(argv[2],argv[3]);@autoreleasepool{NSApplication*app=[NSApplication sharedApplication];[app setActivationPolicy:NSApplicationActivationPolicyRegular];Studio*d=[Studio new];app.delegate=d;[app run];}return 0;}

