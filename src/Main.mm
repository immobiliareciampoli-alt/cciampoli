#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreAudioKit/CoreAudioKit.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "Midi.hpp"
using namespace ciapo;

static NSColor *rgb(int r,int g,int b){return [NSColor colorWithSRGBRed:r/255.0 green:g/255.0 blue:b/255.0 alpha:1];}
static NSColor *ink(){return rgb(237,236,231);}
static NSColor *dim(){return rgb(151,159,165);}
static NSColor *accent(){return rgb(113,211,183);}
static NSColor *panel(){return rgb(35,40,47);}
static NSColor *trackColor(NSUInteger i){NSArray *colors=@[accent(),rgb(131,171,226),rgb(205,163,220),rgb(233,181,119),rgb(199,211,132),rgb(220,146,153)];return colors[i%colors.count];}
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

@interface ChannelStrip : NSObject
@property(nonatomic,strong) AVAudioUnit *instrument;
@property(nonatomic,strong) AVAudioUnitEQ *eq;
@property(nonatomic,strong) AVAudioUnitEffect *compressor;
@property(nonatomic,strong) AVAudioUnit *insert;
@property(nonatomic,strong) AVAudioMixerNode *mixer;
@property(nonatomic) float gainDB,pan,low,mid,high,threshold,headroom,makeup,attack,releaseTime;
@property(nonatomic) BOOL eqOn,compOn,solo,insertOn;
- (void)apply:(BOOL)audible;
@end
@implementation ChannelStrip
- (instancetype)init{if((self=[super init])){_gainDB=-3;_threshold=-18;_headroom=5;_makeup=0;_attack=.01;_releaseTime=.15;_eqOn=YES;_compOn=NO;_insertOn=YES;
    _eq=[[AVAudioUnitEQ alloc]initWithNumberOfBands:3];_eq.bands[0].filterType=AVAudioUnitEQFilterTypeLowShelf;_eq.bands[0].frequency=110;
    _eq.bands[1].filterType=AVAudioUnitEQFilterTypeParametric;_eq.bands[1].frequency=1000;_eq.bands[1].bandwidth=1.5;
    _eq.bands[2].filterType=AVAudioUnitEQFilterTypeHighShelf;_eq.bands[2].frequency=8000;
    for(AVAudioUnitEQFilterParameters *band in _eq.bands)band.bypass=NO;
    _compressor=newCompressor();_mixer=[AVAudioMixerNode new];
}return self;}
- (void)apply:(BOOL)audible{
    self.mixer.outputVolume=audible?powf(10.f,self.gainDB/20):0;self.mixer.pan=self.pan;
    self.eq.bypass=!self.eqOn;self.eq.bands[0].gain=self.low;self.eq.bands[1].gain=self.mid;self.eq.bands[2].gain=self.high;
    if(self.compressor){self.compressor.bypass=!self.compOn;setParam(self.compressor,kDynamicsProcessorParam_Threshold,self.threshold);setParam(self.compressor,kDynamicsProcessorParam_HeadRoom,self.headroom);setParam(self.compressor,kDynamicsProcessorParam_OverallGain,self.makeup);setParam(self.compressor,kDynamicsProcessorParam_AttackTime,self.attack);setParam(self.compressor,kDynamicsProcessorParam_ReleaseTime,self.releaseTime);}
    if([self.insert isKindOfClass:[AVAudioUnitEffect class]])((AVAudioUnitEffect*)self.insert).bypass=!self.insertOn;
}
@end

// A distinct, compact arrangement overview and note display.
@interface Canvas : NSView
@property(nonatomic,assign) Midi *midi;
@property(nonatomic) NSInteger track;
@property(nonatomic) BOOL overview;
@property(nonatomic) double beat;
@property(nonatomic,copy) void (^seek)(double);
@property(nonatomic,copy) void (^selectTrack)(NSInteger);
@end
@implementation Canvas
- (BOOL)isFlipped{return YES;}
- (void)drawRect:(NSRect)dirty{
    (void)dirty;CGFloat w=self.bounds.size.width,h=self.bounds.size.height,l=self.overview?118:45,top=32;
    [rgb(24,28,34) setFill];NSRectFill(self.bounds);
    if(!self.midi||self.track<0||self.track>=(NSInteger)self.midi->tracks.size()){
        [@"Importa un MIDI per iniziare" drawAtPoint:NSMakePoint(28,66) withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:17 weight:NSFontWeightMedium],NSForegroundColorAttributeName:dim()}];return;
    }
    Midi&m=*self.midi;double beats=std::max(4.0,ceil((double)m.end()/m.ppq/4)*4),sx=(w-l-12)/beats;
    NSDictionary *sm=@{NSFontAttributeName:[NSFont monospacedDigitSystemFontOfSize:10 weight:NSFontWeightRegular],NSForegroundColorAttributeName:dim()};
    if(self.overview){
        std::vector<size_t> rows;for(size_t i=0;i<m.tracks.size();i++)if(m.tracks[i].musical())rows.push_back(i);
        CGFloat rowH=std::max<CGFloat>(8,std::min<CGFloat>(62,(h-top-8)/std::max<size_t>(1,rows.size())));
        for(size_t row=0;row<rows.size();row++){size_t i=rows[row];CGFloat y=top+row*rowH;auto notes=m.tracks[i].notes();NSColor *c=trackColor(row);
            [(i==(size_t)self.track?rgb(47,64,69):rgb(35,40,47)) setFill];NSRectFill(NSMakeRect(0,y,w,rowH-1));
            if(rowH>20)[trackName(m,i) drawInRect:NSMakeRect(9,y+8,l-15,rowH-8) withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:11 weight:NSFontWeightMedium],NSForegroundColorAttributeName:ink()}];
            for(auto&n:notes){double x=l+(double)n.start/m.ppq*sx;double ww=std::max(1.4,(double)(n.end-n.start)/m.ppq*sx);double yy=y+3+(127-n.pitch)/127.0*std::max(2.0,rowH-10);
                [[c colorWithAlphaComponent:.38+.42*n.velocity/127.] setFill];NSRectFill(NSMakeRect(x,yy,ww,2));}
        }
    }else{
        auto notes=m.tracks[self.track].notes();int lo=48,hi=84;if(!notes.empty()){lo=127;hi=0;for(auto&n:notes){lo=std::min(lo,n.pitch);hi=std::max(hi,n.pitch);}lo=std::max(0,lo-3);hi=std::min(127,hi+3);if(hi-lo<12){lo=std::max(0,lo-6);hi=std::min(127,hi+6);}}
        double sy=(h-top-8)/(hi-lo+1);for(int k=lo;k<=hi;k++){CGFloat y=top+(hi-k)*sy;int pc=k%12;bool black=pc==1||pc==3||pc==6||pc==8||pc==10;[(black?rgb(29,34,41):rgb(35,40,47)) setFill];NSRectFill(NSMakeRect(l,y,w-l,sy-.5));[(black?rgb(48,53,60):rgb(84,91,99)) setFill];NSRectFill(NSMakeRect(0,y,l-2,sy-.5));if(pc==0&&sy>=8)[[NSString stringWithFormat:@"C%d",k/12-1] drawAtPoint:NSMakePoint(5,y+1) withAttributes:sm];}
        for(auto&n:notes){CGFloat x=l+(double)n.start/m.ppq*sx,y=top+(hi-n.pitch)*sy+1,ww=std::max(2.0,(double)(n.end-n.start)/m.ppq*sx-1),hh=std::max(1.0,sy-2);[[accent() colorWithAlphaComponent:.38+.62*n.velocity/127.] setFill];[[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x,y,ww,hh)xRadius:2 yRadius:2] fill];}
    }
    int step=std::max(1,(int)ceil(38./(4*sx)));for(int b=0;b<=beats;b+=4*step){double x=l+b*sx;[[rgb(100,109,119)colorWithAlphaComponent:.32]setFill];NSRectFill(NSMakeRect(x,top,.8,h-top));[[NSString stringWithFormat:@"%d",b+1] drawAtPoint:NSMakePoint(x+4,10) withAttributes:sm];}
    if(sx>12)for(int b=0;b<=beats;b++){if(b%4==0)continue;[[rgb(100,109,119)colorWithAlphaComponent:.18] setFill];NSRectFill(NSMakeRect(l+b*sx,top,.5,h-top));}
    [rgb(245,184,108)setFill];NSRectFill(NSMakeRect(l+self.beat*sx,top-5,1.5,h-top+5));
}
- (void)mouseDown:(NSEvent*)e{if(!self.midi)return;NSPoint p=[self convertPoint:e.locationInWindow fromView:nil];double l=self.overview?118:45;
    if(self.overview&&p.y>=32){std::vector<size_t> rows;for(size_t i=0;i<self.midi->tracks.size();i++)if(self.midi->tracks[i].musical())rows.push_back(i);double rh=std::max(8.,std::min(62.,(self.bounds.size.height-40)/std::max<size_t>(1,rows.size())));NSInteger r=(NSInteger)((p.y-32)/rh);if(r>=0&&r<(NSInteger)rows.size()&&self.selectTrack)self.selectTrack(rows[r]);}
    if(p.x>=l&&self.seek){double beats=std::max(4.0,ceil((double)self.midi->end()/self.midi->ppq/4)*4);self.seek(std::clamp((p.x-l)/(self.bounds.size.width-l-12)*beats,0.0,beats));}}
@end

@interface Studio:NSObject<NSApplicationDelegate,NSTableViewDataSource,NSTableViewDelegate,NSWindowDelegate>{
    Midi original,working;BOOL loaded,busy,sequenceValid;std::vector<size_t> visibleTracks;double cursor;
}
@property(nonatomic,strong) NSWindow *window;
@property(nonatomic,strong) AVAudioEngine *engine;
@property(nonatomic,strong) AVAudioSequencer *sequence;
@property(nonatomic,strong) NSMutableDictionary<NSNumber*,ChannelStrip*> *strips;
@property(nonatomic,strong) NSMutableDictionary<NSString*,NSWindow*> *pluginWindows;
@property(nonatomic,strong) NSMutableDictionary<NSString*,id> *factories;
@property(nonatomic,strong) NSMutableArray<NSValue*> *instruments,*effects;
@property(nonatomic,strong) NSMutableArray<NSString*> *instrumentNames,*effectNames;
@property(nonatomic,strong) NSPopUpButton *instrumentMenu,*effectMenu,*channelMenu,*exportMenu;
@property(nonatomic,strong) NSTableView *table;
@property(nonatomic,strong) NSButton *playButton,*instrumentButton,*effectButton,*mute,*solo,*eqOn,*compOn,*insertOn,*protect,*applyAll,*applyTrack,*resetButton;
@property(nonatomic,strong) NSSlider *master,*trackGain,*pan,*low,*mid,*high,*threshold,*headroom,*makeup,*attack,*releaseSlider,*timing,*velocity,*duration;
@property(nonatomic,strong) NSMutableDictionary<NSNumber*,NSTextField*> *values;
@property(nonatomic,strong) NSTextField *status,*fileName,*counter,*tempo,*trackTitle,*inspectorTitle;
@property(nonatomic,strong) NSView *mixPanel,*humanPanel;
@property(nonatomic,strong) Canvas *canvas;
@property(nonatomic,strong) NSTimer *timer;
@property(nonatomic,strong) NSURL *sourceURL;
@property(nonatomic,strong) id eventMonitor;
@end

@implementation Studio
- (void)applicationDidFinishLaunching:(NSNotification*)n{
    (void)n;self.engine=[AVAudioEngine new];self.strips=[NSMutableDictionary dictionary];self.pluginWindows=[NSMutableDictionary dictionary];self.factories=[NSMutableDictionary dictionary];self.values=[NSMutableDictionary dictionary];self.instruments=[NSMutableArray array];self.effects=[NSMutableArray array];self.instrumentNames=[NSMutableArray array];self.effectNames=[NSMutableArray array];
    self.window=[[NSWindow alloc]initWithContentRect:NSMakeRect(100,100,1370,810) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable|NSWindowStyleMaskResizable backing:NSBackingStoreBuffered defer:NO];self.window.releasedWhenClosed=NO;self.window.title=@"Ciapò Studio 0.2";self.window.minSize=NSMakeSize(1160,680);self.window.delegate=self;self.window.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    NSView *root=self.window.contentView;root.wantsLayer=YES;root.layer.backgroundColor=rgb(19,23,29).CGColor;CGFloat W=root.bounds.size.width,H=root.bounds.size.height;
    NSView *bar=box(NSMakeRect(15,H-119,W-30,104),panel());bar.autoresizingMask=NSViewWidthSizable|NSViewMinYMargin;[root addSubview:bar];
    [bar addSubview:label(@"Ciapò Studio",NSMakeRect(14,66,235,27),23,ink(),NSFontWeightSemibold)];self.fileName=label(@"Nessun brano",NSMakeRect(16,44,240,20),12,dim());[bar addSubview:self.fileName];
    [bar addSubview:btn(@"Apri MIDI…",NSMakeRect(12,8,105,30),self,@selector(openMidi:))];[bar addSubview:btn(@"+ Aggiungi",NSMakeRect(115,8,102,30),self,@selector(addMidi:))];
    self.exportMenu=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(220,8,130,30) pullsDown:YES];[self.exportMenu addItemsWithTitles:@[@"Esporta MIDI…",@"Tutte le tracce",@"Traccia selezionata"]];self.exportMenu.target=self;self.exportMenu.action=@selector(exportChoice:);[bar addSubview:self.exportMenu];
    CGFloat tx=362;[bar addSubview:btn(@"|◀",NSMakeRect(tx,61,49,32),self,@selector(toStart:))];[bar addSubview:btn(@"◀◀",NSMakeRect(tx+51,61,53,32),self,@selector(back:))];
    self.playButton=btn(@"▶ Riproduci",NSMakeRect(tx+106,61,129,32),self,@selector(toggle:));[bar addSubview:self.playButton];[bar addSubview:btn(@"■ Stop",NSMakeRect(tx+237,61,78,32),self,@selector(stop:))];[bar addSubview:btn(@"▶▶",NSMakeRect(tx+317,61,55,32),self,@selector(forward:))];
    self.counter=label(@"00:00 · 1.0 beat",NSMakeRect(tx+5,23,263,29),20,accent(),NSFontWeightMedium);self.counter.font=[NSFont monospacedDigitSystemFontOfSize:20 weight:NSFontWeightMedium];[bar addSubview:self.counter];
    self.tempo=label(@"120 BPM",NSMakeRect(tx+276,26,130,23),15,ink(),NSFontWeightSemibold);[bar addSubview:self.tempo];
    [bar addSubview:label(@"MASTER",NSMakeRect(tx+410,65,112,23),11,dim(),NSFontWeightSemibold)];self.master=[NSSlider sliderWithValue:.68 minValue:0 maxValue:1 target:self action:@selector(masterChanged:)];self.master.frame=NSMakeRect(tx+408,39,170,24);self.master.continuous=YES;[bar addSubview:self.master];
    [bar addSubview:label(@"Tab / Spazio: play-pausa   ·   ← →: spostamento",NSMakeRect(tx+410,8,340,19),11,dim())];
    CGFloat leftW=242,rightW=318,bodyH=H-177;
    NSView *left=box(NSMakeRect(15,48,leftW,bodyH),panel());left.autoresizingMask=NSViewHeightSizable;[root addSubview:left];
    NSTextField *lt=label(@"Tracce",NSMakeRect(15,bodyH-39,205,27),17,ink(),NSFontWeightSemibold);lt.autoresizingMask=NSViewMinYMargin;[left addSubview:lt];
    NSScrollView *list=[[NSScrollView alloc]initWithFrame:NSMakeRect(8,10,leftW-16,bodyH-59)];list.autoresizingMask=NSViewHeightSizable;list.hasVerticalScroller=YES;list.drawsBackground=NO;
    self.table=[[NSTableView alloc]initWithFrame:list.bounds];self.table.rowHeight=53;self.table.backgroundColor=panel();self.table.headerView=nil;self.table.delegate=self;self.table.dataSource=self;self.table.usesAlternatingRowBackgroundColors=NO;NSTableColumn *col=[[NSTableColumn alloc]initWithIdentifier:@"track"];col.width=leftW-21;[self.table addTableColumn:col];list.documentView=self.table;[left addSubview:list];
    NSView *center=box(NSMakeRect(leftW+25,48,W-leftW-rightW-50,bodyH),panel());center.autoresizingMask=NSViewHeightSizable|NSViewWidthSizable;[root addSubview:center];
    self.trackTitle=label(@"Arrangiamento",NSMakeRect(13,bodyH-41,center.bounds.size.width-257,28),16,ink(),NSFontWeightSemibold);self.trackTitle.autoresizingMask=NSViewWidthSizable|NSViewMinYMargin;[center addSubview:self.trackTitle];
    NSSegmentedControl *mode=[NSSegmentedControl segmentedControlWithLabels:@[@"Arrangiamento",@"Piano roll"] trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(canvasMode:)];mode.frame=NSMakeRect(center.bounds.size.width-237,bodyH-39,225,27);mode.selectedSegment=0;mode.autoresizingMask=NSViewMinXMargin|NSViewMinYMargin;[center addSubview:mode];
    self.canvas=[[Canvas alloc]initWithFrame:NSMakeRect(10,11,center.bounds.size.width-20,bodyH-61)];self.canvas.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;self.canvas.track=-1;self.canvas.overview=YES;__weak Studio *ws=self;self.canvas.seek=^(double b){[ws seek:b resume:YES];};self.canvas.selectTrack=^(NSInteger idx){[ws selectTrackIndex:idx];};[center addSubview:self.canvas];
    NSView *right=box(NSMakeRect(W-rightW-15,48,rightW,bodyH),panel());right.autoresizingMask=NSViewMinXMargin|NSViewHeightSizable;[root addSubview:right];
    self.inspectorTitle=label(@"Canale selezionato",NSMakeRect(13,bodyH-38,rightW-25,25),16,ink(),NSFontWeightSemibold);self.inspectorTitle.autoresizingMask=NSViewMinYMargin;[right addSubview:self.inspectorTitle];
    NSSegmentedControl *tabs=[NSSegmentedControl segmentedControlWithLabels:@[@"Mixer / FX",@"Humanize"] trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(inspectorMode:)];tabs.frame=NSMakeRect(12,bodyH-72,rightW-24,29);tabs.selectedSegment=0;tabs.autoresizingMask=NSViewMinYMargin;[right addSubview:tabs];
    NSScrollView *mixScroll=[[NSScrollView alloc]initWithFrame:NSMakeRect(9,8,rightW-18,bodyH-88)];mixScroll.autoresizingMask=NSViewHeightSizable;mixScroll.hasVerticalScroller=YES;mixScroll.drawsBackground=NO;[right addSubview:mixScroll];self.mixPanel=mixScroll;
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
    NSScrollView *humScroll=[[NSScrollView alloc]initWithFrame:mixScroll.frame];humScroll.autoresizingMask=NSViewHeightSizable;humScroll.hasVerticalScroller=YES;humScroll.drawsBackground=NO;humScroll.hidden=YES;[right addSubview:humScroll];self.humanPanel=humScroll;
    NSView *hum=[[NSView alloc]initWithFrame:NSMakeRect(0,0,ww,425)];humScroll.documentView=hum;CGFloat hy=393;
    [hum addSubview:label(@"Interpretazione MIDI",NSMakeRect(5,hy,ww-10,24),17,ink(),NSFontWeightSemibold)];hy-=39;
    self.timing=[self slider:hum title:@"Timing" y:hy min:0 max:35 value:10 tag:11];hy-=59;self.velocity=[self slider:hum title:@"Dinamica" y:hy min:0 max:20 value:5 tag:12];hy-=59;self.duration=[self slider:hum title:@"Durata" y:hy min:0 max:20 value:4 tag:13];hy-=57;
    self.protect=[NSButton checkboxWithTitle:@"Proteggi note basse (< C2)" target:nil action:NULL];self.protect.frame=NSMakeRect(5,hy,ww-8,24);self.protect.state=NSControlStateValueOn;[hum addSubview:self.protect];hy-=34;
    for(int i=0;i<3;i++){NSButton *b=btn(@[@"Piano",@"Archi",@"Preciso"][i],NSMakeRect(3+i*(ww/3),hy,ww/3-3,28),self,@selector(preset:));b.tag=i;[hum addSubview:b];}hy-=37;
    self.applyAll=btn(@"Applica a tutte le tracce",NSMakeRect(4,hy,ww-9,30),self,@selector(humanize:));[hum addSubview:self.applyAll];hy-=33;self.applyTrack=btn(@"Applica alla traccia selezionata",NSMakeRect(4,hy,ww-9,30),self,@selector(humanize:));self.applyTrack.tag=1;[hum addSubview:self.applyTrack];self.resetButton=btn(@"Ripristina note originali",NSMakeRect(4,hy-34,ww-9,30),self,@selector(resetMidi:));[hum addSubview:self.resetButton];
    self.status=label(@"Pronto · Apri uno o più file MIDI",NSMakeRect(18,9,W-35,27),12,dim());self.status.autoresizingMask=NSViewWidthSizable;[root addSubview:self.status];
    [self configureMenu];[self.window center];[self.window makeKeyAndOrderFront:nil];[NSApp activateIgnoringOtherApps:YES];[self scan:nil];[self syncInspector];[self updateValueLabels];
    self.eventMonitor=[NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown handler:^NSEvent*(NSEvent*e){return [ws keyEvent:e];}];
    self.timer=[NSTimer scheduledTimerWithTimeInterval:.06 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
}
- (NSSlider*)slider:(NSView*)v title:(NSString*)t y:(CGFloat)y min:(double)mi max:(double)ma value:(double)value tag:(NSInteger)tag{
    CGFloat w=v.bounds.size.width;[v addSubview:label(t,NSMakeRect(5,y,w-100,20),12,ink(),NSFontWeightMedium)];NSTextField *val=label(@"",NSMakeRect(w-96,y,90,20),12,accent(),NSFontWeightMedium);val.alignment=NSTextAlignmentRight;self.values[@(tag)]=val;[v addSubview:val];
    NSSlider*s=[NSSlider sliderWithValue:value minValue:mi maxValue:ma target:self action:@selector(sliderChanged:)];s.continuous=YES;s.tag=tag;s.frame=NSMakeRect(4,y-22,w-8,20);[v addSubview:s];return s;
}
- (void)configureMenu{NSMenu*bar=[NSMenu new];NSMenuItem*app=[NSMenuItem new];[bar addItem:app];app.submenu=[NSMenu new];[app.submenu addItemWithTitle:@"Esci da Ciapò Studio" action:@selector(terminate:) keyEquivalent:@"q"];NSMenuItem*f=[NSMenuItem new];[bar addItem:f];f.submenu=[[NSMenu alloc]initWithTitle:@"File"];for(NSArray*a in @[@[@"Apri MIDI…",@"openMidi:",@"o"],@[@"Aggiungi MIDI…",@"addMidi:",@"i"],@[@"Esporta tutte le tracce…",@"exportAll:",@"e"],@[@"Esporta traccia selezionata…",@"exportSelected:",@""]]){NSMenuItem*it=[f.submenu addItemWithTitle:a[0] action:NSSelectorFromString(a[1]) keyEquivalent:a[2]];it.target=self;}NSApp.mainMenu=bar;}
- (NSEvent*)keyEvent:(NSEvent*)e{if(e.window!=self.window||!loaded||(e.modifierFlags&(NSEventModifierFlagCommand|NSEventModifierFlagControl|NSEventModifierFlagOption)))return e;NSResponder*r=self.window.firstResponder;if([r isKindOfClass:[NSTextView class]]&&[(NSTextView*)r isFieldEditor])return e;
    if(e.keyCode==48||e.keyCode==49){if(!e.isARepeat)[self toggle:nil];return nil;}if(e.keyCode==123){[self seek:cursor-4 resume:YES];return nil;}if(e.keyCode==124){[self seek:cursor+4 resume:YES];return nil;}if(e.keyCode==115){[self toStart:nil];return nil;}if(e.keyCode==119){[self seek:(double)working.end()/working.ppq resume:NO];return nil;}return e;}
- (void)message:(NSString*)s{self.status.stringValue=s?:@"Errore sconosciuto";}
- (NSInteger)selectedTrack{NSInteger i=self.table.selectedRow;return i>=0&&i<(NSInteger)visibleTracks.size()?(NSInteger)visibleTracks[i]:-1;}
- (ChannelStrip*)selectedStrip{NSInteger i=[self selectedTrack];return i<0?nil:self.strips[@(i)];}
- (void)selectTrackIndex:(NSInteger)i{for(size_t j=0;j<visibleTracks.size();j++)if(visibleTracks[j]==(size_t)i){[self.table selectRowIndexes:[NSIndexSet indexSetWithIndex:j] byExtendingSelection:NO];[self.table scrollRowToVisible:j];break;}}
- (void)refreshTracks:(NSInteger)select{visibleTracks.clear();for(size_t i=0;i<working.tracks.size();i++)if(working.tracks[i].musical())visibleTracks.push_back(i);[self.table reloadData];if(!visibleTracks.empty()){[self selectTrackIndex:select>=0?select:visibleTracks[0]];if(self.table.selectedRow<0)[self.table selectRowIndexes:[NSIndexSet indexSetWithIndex:0] byExtendingSelection:NO];}[self syncInspector];}
- (NSInteger)numberOfRowsInTableView:(NSTableView*)v{(void)v;return visibleTracks.size();}
- (NSView*)tableView:(NSTableView*)v viewForTableColumn:(NSTableColumn*)column row:(NSInteger)row{(void)v;(void)column;if(row<0||row>=(NSInteger)visibleTracks.size())return nil;size_t i=visibleTracks[row];Track &tr=working.tracks[i];ChannelStrip*s=self.strips[@(i)];NSView*cell=[[NSView alloc]initWithFrame:NSMakeRect(0,0,215,53)];NSView*dot=box(NSMakeRect(5,9,4,36),trackColor(row));[cell addSubview:dot];[cell addSubview:label(trackName(working,i),NSMakeRect(15,31,190,19),12,tr.muted?dim():ink(),NSFontWeightSemibold)];[cell addSubview:label(s.instrument?s.instrument.name:@"Strumento non caricato",NSMakeRect(15,16,190,15),10,dim())];NSString*pan=s.pan<-.02?[NSString stringWithFormat:@"L %.0f",-s.pan*100]:s.pan>.02?[NSString stringWithFormat:@"R %.0f",s.pan*100]:@"C";[cell addSubview:label([NSString stringWithFormat:@"%.0f dB · %@ · %lu note %@%@",s.gainDB,pan,(unsigned long)tr.notes().size(),tr.muted?@"· M":@"",s.solo?@"· S":@""],NSMakeRect(15,1,190,15),10,dim())];return cell;}
- (void)tableViewSelectionDidChange:(NSNotification*)n{(void)n;[self syncInspector];}
- (void)inspectorMode:(NSSegmentedControl*)sender{self.mixPanel.hidden=sender.selectedSegment!=0;self.humanPanel.hidden=sender.selectedSegment!=1;}
- (void)canvasMode:(NSSegmentedControl*)sender{self.canvas.overview=sender.selectedSegment==0;[self syncInspector];}
- (void)syncInspector{NSInteger i=[self selectedTrack];ChannelStrip*s=[self selectedStrip];BOOL have=s!=nil;self.canvas.midi=loaded?&working:nullptr;self.canvas.track=i;self.trackTitle.stringValue=self.canvas.overview?@"Arrangiamento":i>=0?[NSString stringWithFormat:@"Piano roll · %@",trackName(working,i)]:@"Piano roll";self.inspectorTitle.stringValue=i>=0?trackName(working,i):@"Canale selezionato";
    for(NSControl*c in @[self.instrumentMenu,self.effectMenu,self.channelMenu,self.mute,self.solo,self.eqOn,self.insertOn,self.trackGain,self.pan,self.low,self.mid,self.high,self.timing,self.velocity,self.duration,self.applyAll,self.applyTrack,self.resetButton,self.protect])c.enabled=have&&!busy;
    self.instrumentButton.enabled=have&&s.instrument&&!busy;self.effectButton.enabled=have&&s.insert&&!busy;for(NSControl*c in @[self.compOn,self.threshold,self.headroom,self.makeup,self.attack,self.releaseSlider])c.enabled=have&&s.compressor&&!busy;
    self.playButton.enabled=sequenceValid&&!busy;self.exportMenu.enabled=loaded&&!busy;
    if(have){self.trackGain.floatValue=s.gainDB;self.pan.floatValue=s.pan;self.low.floatValue=s.low;self.mid.floatValue=s.mid;self.high.floatValue=s.high;self.threshold.floatValue=s.threshold;self.headroom.floatValue=s.headroom;self.makeup.floatValue=s.makeup;self.attack.floatValue=s.attack;self.releaseSlider.floatValue=s.releaseTime;self.mute.state=working.tracks[i].muted?NSControlStateValueOn:NSControlStateValueOff;self.solo.state=s.solo?NSControlStateValueOn:NSControlStateValueOff;self.eqOn.state=s.eqOn?NSControlStateValueOn:NSControlStateValueOff;self.compOn.state=s.compOn?NSControlStateValueOn:NSControlStateValueOff;self.insertOn.state=s.insertOn?NSControlStateValueOn:NSControlStateValueOff;[self.channelMenu selectItemAtIndex:working.tracks[i].route+1];}
    [self selectMenu:self.instrumentMenu unit:s.instrument list:self.instruments];[self selectMenu:self.effectMenu unit:s.insert list:self.effects];[self updateValueLabels];[self.canvas setNeedsDisplay:YES];
}
- (void)selectMenu:(NSPopUpButton*)menu unit:(AVAudioUnit*)u list:(NSArray<NSValue*>*)list{NSInteger item=0;if(u){AudioComponentDescription a=u.audioComponentDescription;for(NSUInteger i=0;i<list.count;i++){AudioComponentDescription d;[list[i] getValue:&d size:sizeof(d)];if(a.componentType==d.componentType&&a.componentSubType==d.componentSubType&&a.componentManufacturer==d.componentManufacturer){item=i+1;break;}}}[menu selectItemAtIndex:item];}
- (void)updateValueLabels{NSArray<NSSlider*>*sl=@[self.trackGain,self.pan,self.low,self.mid,self.high,self.threshold,self.headroom,self.makeup,self.attack,self.releaseSlider,self.timing,self.velocity,self.duration];for(NSSlider*s in sl){double v=s.doubleValue;NSString*t;if(s.tag==2)t=fabs(v)<.015?@"Centro":[NSString stringWithFormat:@"%@ %.0f%%",v<0?@"L":@"R",fabs(v)*100];else if(s.tag==9||s.tag==10)t=[NSString stringWithFormat:@"%.0f ms",v*1000];else if(s.tag==11)t=[NSString stringWithFormat:@"±%.0f ms",v];else if(s.tag==12)t=[NSString stringWithFormat:@"±%.0f",v];else if(s.tag==13)t=[NSString stringWithFormat:@"±%.0f%%",v];else t=[NSString stringWithFormat:@"%+.1f dB",v];self.values[@(s.tag)].stringValue=t;}}
- (void)sliderChanged:(NSSlider*)sender{[self updateValueLabels];ChannelStrip*s=[self selectedStrip];if(!s||sender.tag>10)return;float v=sender.floatValue;switch(sender.tag){case 1:s.gainDB=v;break;case 2:s.pan=v;break;case 3:s.low=v;break;case 4:s.mid=v;break;case 5:s.high=v;break;case 6:s.threshold=v;break;case 7:s.headroom=v;break;case 8:s.makeup=v;break;case 9:s.attack=v;break;case 10:s.releaseTime=v;break;}[self applyMix];}
- (void)preset:(NSButton*)sender{if(sender.tag==0){self.timing.doubleValue=12;self.velocity.doubleValue=7;self.duration.doubleValue=5;}else if(sender.tag==1){self.timing.doubleValue=16;self.velocity.doubleValue=4;self.duration.doubleValue=8;}else{self.timing.doubleValue=5;self.velocity.doubleValue=3;self.duration.doubleValue=2;}[self updateValueLabels];}
- (void)mixToggle:(NSButton*)sender{NSInteger i=[self selectedTrack];if(i<0)return;ChannelStrip*s=self.strips[@(i)];BOOL on=sender.state==NSControlStateValueOn;switch(sender.tag){case 1:working.tracks[i].muted=on;break;case 2:s.solo=on;break;case 3:s.eqOn=on;break;case 4:s.compOn=on;break;case 5:s.insertOn=on;break;}[self applyMix];}
- (void)applyMix{BOOL any=NO;for(NSNumber*i in self.strips)if(self.strips[i].solo)any=YES;for(NSNumber*i in self.strips){ChannelStrip*s=self.strips[i];[s apply:!working.tracks[i.unsignedIntegerValue].muted&&(!any||s.solo)];}self.engine.mainMixerNode.outputVolume=self.master.floatValue;[self.table reloadData];}
- (void)masterChanged:(id)sender{(void)sender;self.engine.mainMixerNode.outputVolume=self.master.floatValue;}
- (void)scan:(id)sender{(void)sender;if(busy)return;[self scanType:kAudioUnitType_MusicDevice list:self.instruments names:self.instrumentNames];[self scanType:kAudioUnitType_Effect list:self.effects names:self.effectNames];[self.instrumentMenu removeAllItems];[self.instrumentMenu addItemWithTitle:@"Nessuno strumento"];[self.instrumentMenu addItemsWithTitles:self.instrumentNames];[self.effectMenu removeAllItems];[self.effectMenu addItemWithTitle:@"Nessun effetto"];[self.effectMenu addItemsWithTitles:self.effectNames];[self syncInspector];[self message:[NSString stringWithFormat:@"%lu strumenti, %lu effetti AU rilevati",(unsigned long)self.instruments.count,(unsigned long)self.effects.count]];}
- (void)scanType:(OSType)type list:(NSMutableArray*)list names:(NSMutableArray<NSString*>*)names{[list removeAllObjects];[names removeAllObjects];AudioComponentDescription filter={};filter.componentType=type;AudioComponent comp=NULL;while((comp=AudioComponentFindNext(comp,&filter))){AudioComponentDescription d={};if(AudioComponentGetDescription(comp,&d)!=noErr)continue;CFStringRef cf=NULL;if(AudioComponentCopyName(comp,&cf)!=noErr||!cf)continue;NSString*name=CFBridgingRelease(cf);if([names containsObject:name])name=[NSString stringWithFormat:@"%@ (%lu)",name,(unsigned long)names.count+1];[names addObject:name];[list addObject:[NSValue valueWithBytes:&d objCType:@encode(AudioComponentDescription)]];}}
- (void)pause{if(self.sequence.isPlaying){cursor=self.sequence.currentPositionInBeats;[self.sequence stop];}[self panic];self.playButton.title=@"▶ Riproduci";}
- (void)panic{for(ChannelStrip*s in self.strips.allValues)if(s.instrument){AudioUnit u=s.instrument.audioUnit;for(int c=0;c<16;c++){MusicDeviceMIDIEvent(u,0xb0|c,64,0,0);MusicDeviceMIDIEvent(u,0xb0|c,123,0,0);MusicDeviceMIDIEvent(u,0xb0|c,120,0,0);}}}
- (void)stop:(id)sender{(void)sender;[self pause];cursor=0;if(self.sequence)self.sequence.currentPositionInBeats=0;[self tick:nil];}
- (void)toStart:(id)sender{(void)sender;[self seek:0 resume:YES];}
- (void)back:(id)sender{(void)sender;[self seek:cursor-4 resume:YES];}
- (void)forward:(id)sender{(void)sender;[self seek:cursor+4 resume:YES];}
- (void)seek:(double)b resume:(BOOL)resume{if(!loaded)return;BOOL was=self.sequence.isPlaying;[self pause];cursor=std::clamp(b,0.,(double)working.end()/working.ppq);if(self.sequence)self.sequence.currentPositionInBeats=cursor;if(was&&resume&&cursor<(double)working.end()/working.ppq)[self startPlayback];[self tick:nil];}
- (void)toggle:(id)sender{(void)sender;if(!sequenceValid||busy)return;if(self.sequence.isPlaying){[self pause];[self message:@"In pausa"];return;}if(cursor>=(double)working.end()/working.ppq)cursor=0;[self startPlayback];}
- (void)startPlayback{if(!sequenceValid||busy)return;NSError*e=nil;if(!self.engine.isRunning&&![self.engine startAndReturnError:&e]){[self message:e.localizedDescription];return;}self.sequence.currentPositionInBeats=cursor;[self.sequence prepareToPlay];if([self.sequence startAndReturnError:&e]){self.playButton.title=@"❚❚ Pausa";[self message:@"Riproduzione in corso"];}else [self message:e.localizedDescription];}
- (void)tick:(NSTimer*)t{(void)t;if(!loaded)return;if(self.sequence.isPlaying){cursor=self.sequence.currentPositionInBeats;if(cursor>(double)working.end()/working.ppq+.25){[self stop:nil];return;}}self.canvas.beat=cursor;[self.canvas setNeedsDisplay:YES];double secs=secondsAt(working,cursor);self.counter.stringValue=[NSString stringWithFormat:@"%02d:%02d · %.1f beat",(int)secs/60,(int)secs%60,cursor+1];self.tempo.stringValue=[NSString stringWithFormat:@"%.1f BPM",60000000./working.tempoAt((Tick)(cursor*working.ppq))];}
- (void)attach:(AVAudioNode*)node{if(node&&![self.engine.attachedNodes containsObject:node])[self.engine attachNode:node];}
- (void)rebuildGraph{[self pause];[self.engine stop];self.sequence=nil;sequenceValid=NO;
    @try{for(ChannelStrip*s in self.strips.allValues){for(AVAudioNode*n in @[(id)s.instrument?:[NSNull null],s.eq,(id)s.compressor?:[NSNull null],(id)s.insert?:[NSNull null],s.mixer])if([n isKindOfClass:[AVAudioNode class]]&&[self.engine.attachedNodes containsObject:n])[self.engine disconnectNodeOutput:n];}
        for(NSNumber*i in self.strips){ChannelStrip*s=self.strips[i];if(!s.instrument)continue;NSMutableArray<AVAudioNode*>*chain=[NSMutableArray arrayWithObjects:s.instrument,s.eq,nil];if(s.compressor)[chain addObject:s.compressor];if(s.insert)[chain addObject:s.insert];[chain addObject:s.mixer];for(AVAudioNode*n in chain)[self attach:n];for(NSUInteger j=1;j<chain.count;j++)[self.engine connect:chain[j-1] to:chain[j] format:nil];[self.engine connect:s.mixer to:self.engine.mainMixerNode fromBus:0 toBus:self.engine.mainMixerNode.nextAvailableInputBus format:nil];}
        [self applyMix];[self rebuildSequence];
    }@catch(NSException*e){[self message:e.reason];sequenceValid=NO;}[self syncInspector];}
- (void)rebuildSequence{[self pause];self.sequence=nil;sequenceValid=NO;if(!loaded||visibleTracks.empty()){[self syncInspector];return;}try{
        Midi normalized=sequencerMidi(working);NSError*e=nil;self.sequence=[[AVAudioSequencer alloc]initWithAudioEngine:self.engine];if(![self.sequence loadFromData:dataFor(normalized) options:AVMusicSequenceLoadSMF_PreserveTracks error:&e]){[self message:e.localizedDescription];[self syncInspector];return;}
        NSArray<AVMusicTrack*>*tracks=self.sequence.tracks;NSInteger offset=tracks.count==visibleTracks.size()+1?1:0;if(tracks.count!=(NSInteger)visibleTracks.size()+offset){[self message:@"Impossibile associare le tracce MIDI agli strumenti"];[self syncInspector];return;}
        for(size_t j=0;j<visibleTracks.size();j++){ChannelStrip*s=self.strips[@(visibleTracks[j])];AVMusicTrack*t=tracks[j+offset];if(s.instrument)t.destinationAudioUnit=s.instrument;else t.muted=YES;}if(offset)tracks[0].muted=YES;
        cursor=std::clamp(cursor,0.,(double)working.end()/working.ppq);self.sequence.currentPositionInBeats=cursor;sequenceValid=YES;
    }catch(const std::exception&e){[self message:ns(e.what())];}[self syncInspector];[self tick:nil];}
- (void)channelChanged:(id)sender{(void)sender;NSInteger i=[self selectedTrack];if(i<0)return;working.tracks[i].route=(int)self.channelMenu.indexOfSelectedItem-1;[self rebuildSequence];}
- (void)closeEditors{for(NSWindow*w in self.pluginWindows.allValues)[w close];[self.pluginWindows removeAllObjects];[self.factories removeAllObjects];}
- (void)newEngine{[self pause];[self closeEditors];[self.engine stop];self.sequence=nil;sequenceValid=NO;[self.strips removeAllObjects];self.engine=[AVAudioEngine new];cursor=0;}
- (void)ensureStrips{for(size_t i:visibleTracks)if(!self.strips[@(i)]){@try{ChannelStrip*s=[ChannelStrip new];s.instrument=defaultInstrument();self.strips[@(i)]=s;}@catch(NSException*e){[self message:e.reason];}}}
- (void)openMidi:(id)sender{(void)sender;[self importMidi:NO];}
- (void)addMidi:(id)sender{(void)sender;[self importMidi:loaded];}
- (void)importMidi:(BOOL)append{if(busy)return;NSOpenPanel*p=[NSOpenPanel openPanel];p.allowedContentTypes=@[[UTType typeWithFilenameExtension:@"mid"],[UTType typeWithFilenameExtension:@"midi"]];p.allowsMultipleSelection=YES;p.canChooseDirectories=NO;p.message=append?@"Aggiungi file MIDI all'arrangiamento corrente":@"Apri uno o più file MIDI";if([p runModal]!=NSModalResponseOK)return;
    try{std::vector<Midi> imports;for(NSURL*u in p.URLs){NSData*d=[NSData dataWithContentsOfURL:u];if(!d.length)throw std::runtime_error("MIDI vuoto o non leggibile");auto b=(const uint8_t*)d.bytes;imports.push_back(read(Bytes(b,b+d.length)));}
        Midi next=append?working:imports[0],source=append?original:imports[0];size_t start=append?0:1;NSInteger firstAdded=append?(NSInteger)next.tracks.size():-1;
        for(size_t i=start;i<imports.size();i++){NSString*base=p.URLs[i].lastPathComponent.stringByDeletingPathExtension;appendMidi(next,imports[i],base.UTF8String);appendMidi(source,imports[i],base.UTF8String);}
        int musical=0;for(auto&t:next.tracks)if(t.musical())musical++;if(!musical)throw std::runtime_error("Nessuna traccia musicale nel MIDI");if(musical>32)throw std::runtime_error("Versione 0.2: massimo 32 tracce; importa un gruppo piu' piccolo");
        if(!append){[self newEngine];self.sourceURL=p.URLs.firstObject;self.fileName.stringValue=self.sourceURL.lastPathComponent;}else [self pause];working=std::move(next);original=std::move(source);loaded=YES;[self refreshTracks:firstAdded];[self ensureStrips];[self rebuildGraph];[self syncInspector];if(sequenceValid)[self message:[NSString stringWithFormat:@"%d tracce · %@",musical,append?@"MIDI aggiunti sul tempo del progetto":@"Pronto: strumenti e mixer indipendenti"]];
    }catch(const std::exception&e){[self message:ns(e.what())];}}
- (void)exportChoice:(NSPopUpButton*)sender{if(sender.indexOfSelectedItem==2)[self exportSelected:nil];else if(sender.indexOfSelectedItem==1)[self exportAll:nil];}
- (void)exportAll:(id)sender{(void)sender;[self exportMidi:NO];}
- (void)exportSelected:(id)sender{(void)sender;[self exportMidi:YES];}
- (void)exportMidi:(BOOL)selected{if(!loaded)return;NSInteger i=[self selectedTrack];if(selected&&i<0)return;NSSavePanel*p=[NSSavePanel savePanel];p.allowedContentTypes=@[[UTType typeWithFilenameExtension:@"mid"]];p.nameFieldStringValue=[NSString stringWithFormat:@"%@ - Ciapo.mid",selected?trackName(working,i):self.sourceURL.lastPathComponent.stringByDeletingPathExtension];if([p runModal]!=NSModalResponseOK)return;try{Midi m=selected?sequencerMidi(working,(int)i):working;NSError*e=nil;if([dataFor(m)writeToURL:p.URL options:NSDataWritingAtomic error:&e])[self message:@"MIDI esportato · mix ed effetti audio non inclusi nel formato MIDI"];else [self message:e.localizedDescription];}catch(const std::exception&e){[self message:ns(e.what())];}}
- (void)humanize:(NSButton*)sender{if(!loaded||busy)return;try{Humanize o;o.timingMs=self.timing.doubleValue;o.velocity=self.velocity.doubleValue;o.lengthPct=self.duration.doubleValue;o.protectBelow=self.protect.state==NSControlStateValueOn?36:0;Midi next=ciapo::humanize(original,o);for(size_t i=0;i<next.tracks.size();i++){next.tracks[i].route=working.tracks[i].route;next.tracks[i].muted=working.tracks[i].muted;}if(sender.tag==1){NSInteger i=[self selectedTrack];if(i<0)return;working.tracks[i]=std::move(next.tracks[i]);}else working=std::move(next);[self rebuildSequence];[self.table reloadData];if(sequenceValid)[self message:@"Humanize applicato alle note originali · mix e strumenti mantenuti"];}catch(const std::exception&e){[self message:ns(e.what())];}}
- (void)resetMidi:(id)sender{(void)sender;if(!loaded)return;for(size_t i=0;i<original.tracks.size();i++){original.tracks[i].route=working.tracks[i].route;original.tracks[i].muted=working.tracks[i].muted;}working=original;[self rebuildSequence];[self.table reloadData];if(sequenceValid)[self message:@"Note originali ripristinate, mix mantenuto"];}
- (void)selectInstrument:(id)sender{(void)sender;[self chooseUnit:NO];}
- (void)selectEffect:(id)sender{(void)sender;[self chooseUnit:YES];}
- (void)chooseUnit:(BOOL)effect{NSInteger i=[self selectedTrack];if(i<0||busy)return;NSPopUpButton*menu=effect?self.effectMenu:self.instrumentMenu;NSArray<NSValue*>*list=effect?self.effects:self.instruments;NSInteger n=menu.indexOfSelectedItem;if(n<0||n>(NSInteger)list.count)return;ChannelStrip*s=self.strips[@(i)];if(n==0){[self replaceUnit:nil strip:s index:i effect:effect];return;}
    AudioComponentDescription d;[list[n-1]getValue:&d size:sizeof(d)];[self pause];busy=YES;[self syncInspector];[self message:@"Caricamento Audio Unit…"];
    [AVAudioUnit instantiateWithComponentDescription:d options:(AudioComponentInstantiationOptions)0 completionHandler:^(AVAudioUnit*u,NSError*e){dispatch_async(dispatch_get_main_queue(),^{self->busy=NO;if(!u){[self syncInspector];[self message:e.localizedDescription?:@"Impossibile caricare Audio Unit"];return;}[self replaceUnit:u strip:s index:i effect:effect];});}];}
- (void)replaceUnit:(AVAudioUnit*)u strip:(ChannelStrip*)s index:(NSInteger)i effect:(BOOL)effect{[self pause];[self.engine stop];self.sequence=nil;sequenceValid=NO;NSString*k=[NSString stringWithFormat:@"%@-%ld",effect?@"fx":@"instrument",(long)i];[self.pluginWindows[k]close];[self.pluginWindows removeObjectForKey:k];[self.factories removeObjectForKey:k];AVAudioUnit*old=effect?s.insert:s.instrument;
    @try{if(old&&[self.engine.attachedNodes containsObject:old])[self.engine detachNode:old];if(effect)s.insert=u;else s.instrument=u;[self rebuildGraph];if(sequenceValid)[self message:u?[NSString stringWithFormat:@"%@ · %@",trackName(working,i),u.name]:@"Audio Unit rimosso"];}@catch(NSException*ex){[self message:ex.reason];} }
- (void)openInstrument:(id)sender{(void)sender;[self openEditor:NO];}
- (void)openEffect:(id)sender{(void)sender;[self openEditor:YES];}
- (void)showEditor:(NSView*)view controller:(NSViewController*)controller unit:(AVAudioUnit*)unit key:(NSString*)key{if(!view){[self message:@"Questo Audio Unit non espone una finestra personalizzata."];return;}NSSize s=view.frame.size;if(s.width<100||s.height<100)s=NSMakeSize(850,580);NSWindow*w=[[NSWindow alloc]initWithContentRect:NSMakeRect(0,0,s.width,s.height)styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskResizable backing:NSBackingStoreBuffered defer:NO];w.releasedWhenClosed=NO;w.title=unit.name;if(controller)w.contentViewController=controller;else w.contentView=view;self.pluginWindows[key]=w;[w center];[w makeKeyAndOrderFront:nil];}
- (void)openEditor:(BOOL)effect{NSInteger i=[self selectedTrack];ChannelStrip*s=[self selectedStrip];AVAudioUnit*u=effect?s.insert:s.instrument;if(!u)return;NSString*k=[NSString stringWithFormat:@"%@-%ld",effect?@"fx":@"instrument",(long)i];if(self.pluginWindows[k]){[self.pluginWindows[k]makeKeyAndOrderFront:nil];return;}if(!self.engine.isRunning){NSError*e=nil;[self.engine startAndReturnError:&e];}
    AudioUnit au=u.audioUnit;UInt32 size=0;Boolean writable=false;if(AudioUnitGetPropertyInfo(au,kAudioUnitProperty_CocoaUI,kAudioUnitScope_Global,0,&size,&writable)==noErr&&size>=sizeof(AudioUnitCocoaViewInfo)){std::vector<uint8_t>buf(size);if(AudioUnitGetProperty(au,kAudioUnitProperty_CocoaUI,kAudioUnitScope_Global,0,buf.data(),&size)==noErr){AudioUnitCocoaViewInfo*v=(AudioUnitCocoaViewInfo*)buf.data();NSURL*url=(__bridge NSURL*)v->mCocoaAUViewBundleLocation;NSString*className=(__bridge NSString*)v->mCocoaAUViewClass[0];NSBundle*b=[NSBundle bundleWithURL:url];Class c=[b classNamed:className];NSView*view=nil;if(c&&[c instancesRespondToSelector:@selector(uiViewForAudioUnit:withSize:)]){id<AUCocoaUIBase>factory=[[c alloc]init];self.factories[k]=factory;view=[factory uiViewForAudioUnit:au withSize:NSMakeSize(1060,620)];}size_t n=(size-sizeof(CFURLRef))/sizeof(CFStringRef);for(size_t j=0;j<n;j++)if(v->mCocoaAUViewClass[j])CFRelease(v->mCocoaAUViewClass[j]);if(v->mCocoaAUViewBundleLocation)CFRelease(v->mCocoaAUViewBundleLocation);if(view){[self showEditor:view controller:nil unit:u key:k];return;}}}
    [u.AUAudioUnit requestViewControllerWithCompletionHandler:^(AUViewControllerBase*vc){dispatch_async(dispatch_get_main_queue(),^{ChannelStrip*current=self.strips[@(i)];if((effect?current.insert:current.instrument)==u&&!self.pluginWindows[k])[self showEditor:vc.view controller:vc unit:u key:k];});}];}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)app{(void)app;return YES;}
- (void)applicationWillTerminate:(NSNotification*)n{(void)n;[self.timer invalidate];if(self.eventMonitor)[NSEvent removeMonitor:self.eventMonitor];[self pause];[self.engine stop];[self closeEditors];}
@end

// Run on a real macOS CI machine without opening a GUI or starting hardware.
static int audioSelfTest(const char *file){@autoreleasepool{@try{
    NSData*d=[NSData dataWithContentsOfFile:[NSString stringWithUTF8String:file]];if(!d.length)return 3;auto p=(const uint8_t*)d.bytes;Midi m=read(Bytes(p,p+d.length));Midi norm=sequencerMidi(m);
    AVAudioEngine*e=[AVAudioEngine new];AVAudioSequencer*seq=[[AVAudioSequencer alloc]initWithAudioEngine:e];NSError*err=nil;if(![seq loadFromData:dataFor(norm) options:AVMusicSequenceLoadSMF_PreserveTracks error:&err]){fprintf(stderr,"MIDI import: %s\n",err.localizedDescription.UTF8String);return 4;}
    NSUInteger want=norm.tracks.size()-1,n=seq.tracks.count;fprintf(stdout,"AVAudioSequencer: %lu tracks from %lu musical tracks\n",(unsigned long)n,(unsigned long)want);if(n!=want&&n!=want+1)return 5;
    NSMutableArray<ChannelStrip*>*strips=[NSMutableArray array];for(NSUInteger i=0;i<want;i++){ChannelStrip*s=[ChannelStrip new];s.instrument=defaultInstrument();if(!s.instrument||!s.compressor)return 6;[strips addObject:s];for(AVAudioNode*node in @[s.instrument,s.eq,s.compressor,s.mixer])[e attachNode:node];[e connect:s.instrument to:s.eq format:nil];[e connect:s.eq to:s.compressor format:nil];[e connect:s.compressor to:s.mixer format:nil];[e connect:s.mixer to:e.mainMixerNode fromBus:0 toBus:e.mainMixerNode.nextAvailableInputBus format:nil];seq.tracks[i+(n==want+1?1:0)].destinationAudioUnit=s.instrument;s.pan=i?.5:-.5;s.low=3;s.compOn=YES;[s apply:YES];if(fabs(s.mixer.pan-s.pan)>.01||fabs(s.eq.bands[0].gain-3)>.01||!setParam(s.compressor,kDynamicsProcessorParam_Threshold,-18))return 7;}
    if(want>1&&seq.tracks[n-1].destinationAudioUnit==seq.tracks[n-2].destinationAudioUnit)return 8;fprintf(stdout,"Audio graph: independent instruments, channel mixers, EQ, compressor and MIDI destinations passed.\n");return 0;
}@catch(NSException*x){fprintf(stderr,"Audio graph: %s\n",x.reason.UTF8String);return 9;}}}
int main(int argc,const char*argv[]){if(argc==3&&std::string(argv[1])=="--audio-self-test")return audioSelfTest(argv[2]);@autoreleasepool{NSApplication*app=[NSApplication sharedApplication];[app setActivationPolicy:NSApplicationActivationPolicyRegular];Studio*d=[Studio new];app.delegate=d;[app run];}return 0;}
