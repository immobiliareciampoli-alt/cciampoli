#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreAudioKit/CoreAudioKit.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "Midi.hpp"

using namespace ciapo;
static NSColor *rgb(int r,int g,int b){return [NSColor colorWithSRGBRed:r/255.0 green:g/255.0 blue:b/255.0 alpha:1];}
static NSColor *ink(){return rgb(237,236,231);}
static NSColor *dim(){return rgb(147,154,161);}
static NSColor *accent(){return rgb(113,211,183);}
static NSColor *panel(){return rgb(35,40,47);}
static NSTextField *label(NSString *s,NSRect f,CGFloat size,NSColor *color,NSFontWeight weight=NSFontWeightRegular){
    NSTextField *v=[NSTextField labelWithString:s];v.frame=f;v.font=[NSFont systemFontOfSize:size weight:weight];v.textColor=color;v.lineBreakMode=NSLineBreakByTruncatingTail;return v;
}
static NSButton *btn(NSString *s,NSRect f,id target,SEL action){
    NSButton *v=[NSButton buttonWithTitle:s target:target action:action];v.frame=f;v.bezelStyle=NSBezelStyleRounded;return v;
}
static NSView *box(NSRect f,NSColor *c){
    NSView *v=[[NSView alloc]initWithFrame:f];v.wantsLayer=YES;v.layer.backgroundColor=c.CGColor;v.layer.cornerRadius=9;return v;
}
static NSString *ns(const std::string&s){NSString *v=[[NSString alloc]initWithBytes:s.data() length:s.size() encoding:NSUTF8StringEncoding];return v?:@"Traccia";}
static NSData *dataFor(const Midi &m,bool playback){auto d=write(m,playback);return [NSData dataWithBytes:d.data() length:d.size()];}
static NSString *errorText(const std::exception&e){return ns(e.what());}

@interface Roll : NSView
@property(nonatomic,assign) Midi *midi;
@property(nonatomic) NSInteger track;
@property(nonatomic) double beat;
@property(nonatomic,copy) void (^seek)(double);
@end
@implementation Roll
- (BOOL)isFlipped{return YES;}
- (void)drawRect:(NSRect)dirty{
    (void)dirty;
    CGFloat w=self.bounds.size.width,h=self.bounds.size.height,l=44,top=32;
    [rgb(24,28,34) setFill];NSRectFill(self.bounds);
    if(!self.midi||self.track<0||self.track>=(NSInteger)self.midi->tracks.size()){
        NSDictionary *a=@{NSFontAttributeName:[NSFont systemFontOfSize:17 weight:NSFontWeightMedium],NSForegroundColorAttributeName:dim()};
        [@"Importa un MIDI per iniziare" drawAtPoint:NSMakePoint(28,66) withAttributes:a];return;
    }
    Midi &m=*self.midi;auto notes=m.tracks[self.track].notes();
    int lo=48,hi=84;if(!notes.empty()){lo=127;hi=0;for(auto&n:notes){lo=std::min(lo,n.pitch);hi=std::max(hi,n.pitch);}lo=std::max(0,lo-3);hi=std::min(127,hi+3);if(hi-lo<12){lo=std::max(0,lo-6);hi=std::min(127,hi+6);}}
    double beats=std::max(4.0,std::ceil((double)m.end()/m.ppq/4)*4),sx=(w-l-12)/beats,sy=(h-top-8)/(hi-lo+1);
    NSDictionary *sm=@{NSFontAttributeName:[NSFont monospacedDigitSystemFontOfSize:10 weight:NSFontWeightRegular],NSForegroundColorAttributeName:dim()};
    for(int k=lo;k<=hi;k++){
        CGFloat y=top+(hi-k)*sy;int pc=k%12;bool black=pc==1||pc==3||pc==6||pc==8||pc==10;
        [(black?rgb(29,34,41):rgb(35,40,47)) setFill];NSRectFill(NSMakeRect(l,y,w-l,sy-0.5));
        [(black?rgb(48,53,60):rgb(84,91,99)) setFill];NSRectFill(NSMakeRect(0,y,l-2,sy-0.5));
        if(pc==0&&sy>=8)[[NSString stringWithFormat:@"C%d",k/12-1] drawAtPoint:NSMakePoint(5,y+1) withAttributes:sm];
    }
    int step=std::max(1,(int)std::ceil(36.0/(4*sx)));
    for(int b=0;b<=beats;b+=4*step){double x=l+b*sx;[rgb(68,76,83) setFill];NSRectFill(NSMakeRect(x,top,0.8,h-top));[[NSString stringWithFormat:@"%.0f",(double)b+1] drawAtPoint:NSMakePoint(x+4,10) withAttributes:sm];}
    if(sx>12)for(int b=0;b<=beats;b++){if(b%4==0)continue;[rgb(48,54,62) setFill];NSRectFill(NSMakeRect(l+b*sx,top,.5,h-top));}
    for(auto&n:notes){
        CGFloat x=l+(double)n.start/m.ppq*sx,y=top+(hi-n.pitch)*sy+1;
        CGFloat ww=std::max(2.0,(double)(n.end-n.start)/m.ppq*sx-1),hh=std::max(1.0,sy-2);
        [[accent() colorWithAlphaComponent:.38+.62*n.velocity/127.0] setFill];[[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x,y,ww,hh) xRadius:2 yRadius:2] fill];
    }
    [rgb(245,184,108) setFill];NSRectFill(NSMakeRect(l+self.beat*sx,top-5,1.5,h-top+5));
}
- (void)mouseDown:(NSEvent*)e{if(!self.midi||!self.seek)return;NSPoint p=[self convertPoint:e.locationInWindow fromView:nil];double beats=std::max(4.0,std::ceil((double)self.midi->end()/self.midi->ppq/4)*4);self.seek(std::clamp((p.x-44)/(self.bounds.size.width-56)*beats,0.0,beats));}
@end

@interface Studio : NSObject<NSApplicationDelegate,NSTableViewDataSource,NSTableViewDelegate,NSWindowDelegate>{
    Midi original, working; BOOL loaded, loadingInstrument, sequenceValid;
    std::vector<size_t> visibleTracks;
}
@property(nonatomic,strong) NSWindow *window;
@property(nonatomic,strong) NSWindow *pluginWindow;
@property(nonatomic,strong) id cocoaFactory;
@property(nonatomic,strong) AVAudioEngine *engine;
@property(nonatomic,strong) AVAudioSequencer *sequence;
@property(nonatomic,strong) AVAudioUnit *instrument;
@property(nonatomic,strong) NSMutableArray<NSValue*> *components;
@property(nonatomic,strong) NSPopUpButton *plugins;
@property(nonatomic,strong) NSTableView *table;
@property(nonatomic,strong) NSPopUpButton *channel;
@property(nonatomic,strong) NSButton *mute;
@property(nonatomic,strong) NSButton *playButton;
@property(nonatomic,strong) NSButton *pluginButton;
@property(nonatomic,strong) NSButton *humanizeButton;
@property(nonatomic,strong) NSButton *humanizeTrackButton;
@property(nonatomic,strong) NSButton *resetButton;
@property(nonatomic,strong) NSButton *exportButton;
@property(nonatomic,strong) NSSlider *timing;
@property(nonatomic,strong) NSSlider *velocity;
@property(nonatomic,strong) NSSlider *duration;
@property(nonatomic,strong) NSSlider *volume;
@property(nonatomic,strong) NSTextField *timingValue;
@property(nonatomic,strong) NSTextField *velocityValue;
@property(nonatomic,strong) NSTextField *durationValue;
@property(nonatomic,strong) NSTextField *status;
@property(nonatomic,strong) NSTextField *fileName;
@property(nonatomic,strong) NSTextField *tempo;
@property(nonatomic,strong) NSTextField *counter;
@property(nonatomic,strong) NSTextField *trackTitle;
@property(nonatomic,strong) NSButton *protect;
@property(nonatomic,strong) Roll *roll;
@property(nonatomic,strong) NSTimer *timer;
@property(nonatomic,strong) NSURL *sourceURL;
@end

@implementation Studio
- (void)applicationDidFinishLaunching:(NSNotification*)n{
    (void)n;
    self.engine=[AVAudioEngine new];
    self.components=[NSMutableArray array];
    self.window=[[NSWindow alloc]initWithContentRect:NSMakeRect(100,100,1220,740) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable|NSWindowStyleMaskResizable backing:NSBackingStoreBuffered defer:NO];
    self.window.releasedWhenClosed=NO;self.window.title=@"Ciapò Studio";self.window.minSize=NSMakeSize(1120,690);self.window.delegate=self;
    self.window.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    NSView *root=self.window.contentView;root.wantsLayer=YES;root.layer.backgroundColor=rgb(19,23,29).CGColor;
    CGFloat W=root.bounds.size.width,H=root.bounds.size.height;
    NSView *toolbar=box(NSMakeRect(16,H-123,W-32,106),panel());toolbar.autoresizingMask=NSViewWidthSizable|NSViewMinYMargin;[root addSubview:toolbar];
    [toolbar addSubview:label(@"Ciapò Studio",NSMakeRect(16,65,215,29),24,ink(),NSFontWeightSemibold)];
    self.fileName=label(@"Nessun progetto MIDI",NSMakeRect(17,45,208,20),12,dim());[toolbar addSubview:self.fileName];
    [toolbar addSubview:btn(@"Apri MIDI…",NSMakeRect(14,10,110,28),self,@selector(openMidi:))];
    self.exportButton=btn(@"Esporta…",NSMakeRect(121,10,95,28),self,@selector(exportMidi:));self.exportButton.enabled=NO;[toolbar addSubview:self.exportButton];
    self.plugins=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(238,62,281,28) pullsDown:NO];self.plugins.target=self;self.plugins.action=@selector(selectPlugin:);[toolbar addSubview:self.plugins];
    self.pluginButton=btn(@"Apri strumento",NSMakeRect(238,12,140,30),self,@selector(openPlugin:));self.pluginButton.enabled=NO;[toolbar addSubview:self.pluginButton];
    [toolbar addSubview:btn(@"Riscansiona AU",NSMakeRect(380,12,135,30),self,@selector(scan:))];
    self.playButton=btn(@"▶  Riproduci",NSMakeRect(539,58,136,35),self,@selector(toggle:));self.playButton.enabled=NO;[toolbar addSubview:self.playButton];
    [toolbar addSubview:btn(@"■  Stop",NSMakeRect(677,58,89,35),self,@selector(stop:))];
    self.counter=label(@"00:00  ·  1.1",NSMakeRect(543,16,215,28),19,accent(),NSFontWeightMedium);self.counter.font=[NSFont monospacedDigitSystemFontOfSize:19 weight:NSFontWeightMedium];[toolbar addSubview:self.counter];
    self.tempo=label(@"120 BPM",NSMakeRect(782,65,140,24),17,ink(),NSFontWeightSemibold);[toolbar addSubview:self.tempo];
    [toolbar addSubview:label(@"VOLUME MASTER",NSMakeRect(785,35,135,18),10,dim(),NSFontWeightMedium)];
    self.volume=[NSSlider sliderWithValue:.75 minValue:0 maxValue:1 target:self action:@selector(volumeChanged:)];self.volume.frame=NSMakeRect(781,11,190,20);[toolbar addSubview:self.volume];
    NSView *left=box(NSMakeRect(16,54,234,H-192),panel());left.autoresizingMask=NSViewHeightSizable;[root addSubview:left];
    NSTextField *lt=label(@"Tracce MIDI",NSMakeRect(14,left.bounds.size.height-37,200,25),16,ink(),NSFontWeightSemibold);lt.autoresizingMask=NSViewMinYMargin;[left addSubview:lt];
    NSScrollView *scroll=[[NSScrollView alloc]initWithFrame:NSMakeRect(10,101,214,left.bounds.size.height-145)];scroll.autoresizingMask=NSViewHeightSizable;scroll.hasVerticalScroller=YES;scroll.drawsBackground=NO;
    self.table=[[NSTableView alloc]initWithFrame:scroll.bounds];self.table.backgroundColor=panel();self.table.rowHeight=34;self.table.usesAlternatingRowBackgroundColors=NO;self.table.delegate=self;self.table.dataSource=self;self.table.headerView=nil;
    NSTableColumn *c=[[NSTableColumn alloc]initWithIdentifier:@"track"];c.width=209;[self.table addTableColumn:c];scroll.documentView=self.table;[left addSubview:scroll];
    [left addSubview:label(@"CANALE KONTAKT",NSMakeRect(14,73,202,18),10,dim(),NSFontWeightSemibold)];
    self.channel=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(12,39,208,30) pullsDown:NO];[self.channel addItemWithTitle:@"Originale"];for(int i=1;i<=16;i++)[self.channel addItemWithTitle:[NSString stringWithFormat:@"Canale %d",i]];self.channel.target=self;self.channel.action=@selector(channelChanged:);self.channel.enabled=NO;[left addSubview:self.channel];
    self.mute=[NSButton checkboxWithTitle:@"Escludi dalla riproduzione" target:self action:@selector(muteChanged:)];self.mute.frame=NSMakeRect(14,12,211,23);self.mute.enabled=NO;[left addSubview:self.mute];
    NSView *center=box(NSMakeRect(260,54,W-260-278,H-192),panel());center.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;[root addSubview:center];
    self.trackTitle=label(@"Piano roll",NSMakeRect(14,center.bounds.size.height-38,center.bounds.size.width-25,25),16,ink(),NSFontWeightSemibold);self.trackTitle.autoresizingMask=NSViewWidthSizable|NSViewMinYMargin;[center addSubview:self.trackTitle];
    self.roll=[[Roll alloc]initWithFrame:NSMakeRect(10,11,center.bounds.size.width-20,center.bounds.size.height-57)];self.roll.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;self.roll.track=-1;__weak Studio *weakSelf=self;self.roll.seek=^(double b){[weakSelf seek:b];};[center addSubview:self.roll];
    NSView *right=box(NSMakeRect(W-268,54,252,H-192),panel());right.autoresizingMask=NSViewHeightSizable|NSViewMinXMargin;[root addSubview:right];
    CGFloat rh=right.bounds.size.height;
    NSTextField *title=label(@"Humanize",NSMakeRect(15,rh-42,217,27),20,ink(),NSFontWeightSemibold);title.autoresizingMask=NSViewMinYMargin;[right addSubview:title];
    NSTextField *info=label(@"Varia timing, dinamica e durata.",NSMakeRect(15,rh-67,224,20),11,dim());info.autoresizingMask=NSViewMinYMargin;[right addSubview:info];
    self.timing=[self addSlider:right title:@"Timing" y:rh-115 max:35 value:10 out:NULL];self.timingValue=[self addValue:right y:rh-115];
    self.velocity=[self addSlider:right title:@"Dinamica" y:rh-180 max:20 value:5 out:NULL];self.velocityValue=[self addValue:right y:rh-180];
    self.duration=[self addSlider:right title:@"Durata" y:rh-245 max:20 value:4 out:NULL];self.durationValue=[self addValue:right y:rh-245];
    self.protect=[NSButton checkboxWithTitle:@"Proteggi note basse (< C2)" target:nil action:NULL];self.protect.frame=NSMakeRect(13,rh-308,230,25);self.protect.state=NSControlStateValueOn;self.protect.autoresizingMask=NSViewMinYMargin;[right addSubview:self.protect];
    NSButton *gentle=btn(@"Piano",NSMakeRect(13,rh-347,70,29),self,@selector(preset:));gentle.tag=0;gentle.autoresizingMask=NSViewMinYMargin;[right addSubview:gentle];
    NSButton *orch=btn(@"Archi",NSMakeRect(87,rh-347,70,29),self,@selector(preset:));orch.tag=1;orch.autoresizingMask=NSViewMinYMargin;[right addSubview:orch];
    NSButton *tight=btn(@"Preciso",NSMakeRect(161,rh-347,78,29),self,@selector(preset:));tight.tag=2;tight.autoresizingMask=NSViewMinYMargin;[right addSubview:tight];
    self.humanizeButton=btn(@"Applica a tutte le tracce",NSMakeRect(13,rh-397,226,34),self,@selector(humanize:));self.humanizeButton.autoresizingMask=NSViewMinYMargin;self.humanizeButton.enabled=NO;[right addSubview:self.humanizeButton];
    self.humanizeTrackButton=btn(@"Applica alla traccia selezionata",NSMakeRect(13,rh-429,226,30),self,@selector(humanize:));self.humanizeTrackButton.tag=1;self.humanizeTrackButton.autoresizingMask=NSViewMinYMargin;self.humanizeTrackButton.enabled=NO;[right addSubview:self.humanizeTrackButton];
    self.resetButton=btn(@"Ripristina MIDI originale",NSMakeRect(13,rh-461,226,30),self,@selector(resetMidi:));self.resetButton.autoresizingMask=NSViewMinYMargin;self.resetButton.enabled=NO;[right addSubview:self.resetButton];
    self.status=label(@"Pronto · Apri un MIDI e scegli uno strumento AU",NSMakeRect(19,12,W-38,28),12,dim());self.status.autoresizingMask=NSViewWidthSizable;[root addSubview:self.status];
    [self sliderChanged:nil];
    [self configureMenu];[self.window center];[self.window makeKeyAndOrderFront:nil];[NSApp activateIgnoringOtherApps:YES];
    [self scan:nil];self.timer=[NSTimer scheduledTimerWithTimeInterval:0.06 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
}
- (NSSlider*)addSlider:(NSView*)v title:(NSString*)t y:(CGFloat)y max:(double)max value:(double)value out:(void*)unused{
    (void)unused;NSTextField *l=label(t,NSMakeRect(15,y,140,22),13,ink(),NSFontWeightMedium);l.autoresizingMask=NSViewMinYMargin;[v addSubview:l];
    NSSlider *s=[NSSlider sliderWithValue:value minValue:0 maxValue:max target:self action:@selector(sliderChanged:)];s.frame=NSMakeRect(14,y-28,224,23);s.autoresizingMask=NSViewMinYMargin;[v addSubview:s];return s;
}
- (NSTextField*)addValue:(NSView*)v y:(CGFloat)y {NSTextField *l=label(@"",NSMakeRect(155,y,81,22),13,accent(),NSFontWeightMedium);l.alignment=NSTextAlignmentRight;l.autoresizingMask=NSViewMinYMargin;[v addSubview:l];return l;}
- (void)sliderChanged:(id)sender {(void)sender;self.timingValue.stringValue=[NSString stringWithFormat:@"±%.0f ms",self.timing.doubleValue];self.velocityValue.stringValue=[NSString stringWithFormat:@"±%.0f",self.velocity.doubleValue];self.durationValue.stringValue=[NSString stringWithFormat:@"±%.0f%%",self.duration.doubleValue];}
- (void)preset:(NSButton*)sender {if(sender.tag==0){self.timing.doubleValue=12;self.velocity.doubleValue=7;self.duration.doubleValue=5;}else if(sender.tag==1){self.timing.doubleValue=16;self.velocity.doubleValue=4;self.duration.doubleValue=8;}else{self.timing.doubleValue=5;self.velocity.doubleValue=3;self.duration.doubleValue=2;}[self sliderChanged:nil];}
- (void)configureMenu{
    NSMenu *bar=[NSMenu new];NSMenuItem *app=[NSMenuItem new];[bar addItem:app];app.submenu=[NSMenu new];[app.submenu addItemWithTitle:@"Esci da Ciapò Studio" action:@selector(terminate:) keyEquivalent:@"q"];
    NSMenuItem *f=[NSMenuItem new];f.title=@"File";[bar addItem:f];f.submenu=[[NSMenu alloc]initWithTitle:@"File"];
    for(NSArray *a in @[@[@"Apri MIDI…",@"openMidi:",@"o"],@[@"Esporta MIDI…",@"exportMidi:",@"e"],@[@"Riproduci / Pausa",@"toggle:",@"p"]]){NSMenuItem *item=[f.submenu addItemWithTitle:a[0] action:NSSelectorFromString(a[1]) keyEquivalent:a[2]];item.target=self;}
    NSApp.mainMenu=bar;
}
- (void)message:(NSString*)s {self.status.stringValue=s ?: @"Errore sconosciuto";}
- (void)scan:(id)sender{
    (void)sender;if(loadingInstrument)return;
    [self.components removeAllObjects];[self.plugins removeAllItems];[self.plugins addItemWithTitle:@"Scegli uno strumento Audio Unit…"];
    AudioComponentDescription filter={};filter.componentType=kAudioUnitType_MusicDevice;
    AudioComponent comp=NULL;NSInteger kontakt=-1,existing=-1;
    while((comp=AudioComponentFindNext(comp,&filter))){
        AudioComponentDescription d={};if(AudioComponentGetDescription(comp,&d)!=noErr)continue;
        CFStringRef cf=NULL;if(AudioComponentCopyName(comp,&cf)!=noErr||!cf)continue;
        NSString *name=CFBridgingRelease(cf);NSString *menuName=name;if([self.plugins itemWithTitle:menuName])menuName=[NSString stringWithFormat:@"%@ (%lu)",name,(unsigned long)self.components.count+1];[self.plugins addItemWithTitle:menuName];[self.components addObject:[NSValue valueWithBytes:&d objCType:@encode(AudioComponentDescription)]];
        if([name rangeOfString:@"Kontakt" options:NSCaseInsensitiveSearch].location!=NSNotFound&&kontakt<0)kontakt=self.components.count;
        if(self.instrument){AudioComponentDescription a=self.instrument.audioComponentDescription;if(a.componentType==d.componentType&&a.componentSubType==d.componentSubType&&a.componentManufacturer==d.componentManufacturer)existing=self.components.count;}
    }
    [self.plugins selectItemAtIndex:existing>0?existing:0];
    if(kontakt>0)[self message:[NSString stringWithFormat:@"Kontakt trovato · %lu strumenti AU disponibili",(unsigned long)self.components.count]];
    else [self message:[NSString stringWithFormat:@"%lu strumenti AU disponibili · Se manca Kontakt verifica Native Access",(unsigned long)self.components.count]];
}
- (void)selectPlugin:(id)sender{
    (void)sender;NSInteger i=self.plugins.indexOfSelectedItem;if(i<1||i>(NSInteger)self.components.count||loadingInstrument)return;
    AudioComponentDescription d={};[self.components[i-1] getValue:&d size:sizeof(d)];
    [self stop:nil];self.pluginButton.enabled=NO;self.playButton.enabled=NO;self.plugins.enabled=NO;loadingInstrument=YES;
    [self message:@"Caricamento dello strumento…"];
    [AVAudioUnit instantiateWithComponentDescription:d options:(AudioComponentInstantiationOptions)0 completionHandler:^(AVAudioUnit *unit,NSError *error){
        dispatch_async(dispatch_get_main_queue(), ^{
            self->loadingInstrument=NO;self.plugins.enabled=YES;
            if(!unit){[self message:error.localizedDescription?:@"Impossibile caricare lo strumento."];self.playButton.enabled=self->loaded&&self.instrument&&self->sequenceValid;self.pluginButton.enabled=self.instrument!=nil;[self scan:nil];[self message:error.localizedDescription?:@"Impossibile caricare lo strumento."];return;}
            [self.pluginWindow close];self.pluginWindow=nil;self.cocoaFactory=nil;
            self.sequence=nil;self->sequenceValid=NO;[self.engine stop];
            if(self.instrument)[self.engine detachNode:self.instrument];
            self.instrument=unit;
            @try{
                [self.engine attachNode:unit];[self.engine connect:unit to:self.engine.mainMixerNode format:nil];self.engine.mainMixerNode.outputVolume=self.volume.floatValue;NSError *audioError=nil;[self.engine startAndReturnError:&audioError];
                self.pluginButton.enabled=YES;[self rebuild];if(audioError)[self message:audioError.localizedDescription];else [self message:[NSString stringWithFormat:@"%@ pronto · Apri strumento e carica i tuoi suoni",unit.name]];
            }@catch(NSException *ex){self.instrument=nil;[self message:ex.reason];}
        });
    }];
}
- (void)showPluginView:(NSView*)view controller:(NSViewController*)controller{
    if(!view){[self message:@"Questo Audio Unit non espone un'interfaccia Cocoa accessibile."];return;}
    NSSize s=view.frame.size;if(s.width<100||s.height<100)s=NSMakeSize(870,580);
    self.pluginWindow=[[NSWindow alloc]initWithContentRect:NSMakeRect(0,0,s.width,s.height) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskResizable backing:NSBackingStoreBuffered defer:NO];
    self.pluginWindow.releasedWhenClosed=NO;self.pluginWindow.title=self.instrument.name;
    if(controller)self.pluginWindow.contentViewController=controller;else self.pluginWindow.contentView=view;
    [self.pluginWindow center];[self.pluginWindow makeKeyAndOrderFront:nil];
}
- (void)openPlugin:(id)sender{
    (void)sender;if(!self.instrument)return;if(self.pluginWindow){[self.pluginWindow makeKeyAndOrderFront:nil];return;}
    AudioUnit au=self.instrument.audioUnit;UInt32 size=0;Boolean writable=false;
    if(AudioUnitGetPropertyInfo(au,kAudioUnitProperty_CocoaUI,kAudioUnitScope_Global,0,&size,&writable)==noErr&&size>=sizeof(AudioUnitCocoaViewInfo)){
        std::vector<uint8_t> buf(size);
        if(AudioUnitGetProperty(au,kAudioUnitProperty_CocoaUI,kAudioUnitScope_Global,0,buf.data(),&size)==noErr){
            AudioUnitCocoaViewInfo *i=(AudioUnitCocoaViewInfo*)buf.data();
            NSURL *url=(__bridge NSURL*)i->mCocoaAUViewBundleLocation;
            NSString *className=(__bridge NSString*)i->mCocoaAUViewClass[0];
            NSBundle *bundle=[NSBundle bundleWithURL:url];Class cls=[bundle classNamed:className];
            NSView *view=nil;
            if(cls&&[cls instancesRespondToSelector:@selector(uiViewForAudioUnit:withSize:)]){
                id<AUCocoaUIBase> factory=[[cls alloc]init];self.cocoaFactory=factory;view=[factory uiViewForAudioUnit:au withSize:NSMakeSize(1080,620)];
            }
            size_t count=(size-sizeof(CFURLRef))/sizeof(CFStringRef);
            for(size_t j=0;j<count;j++)if(i->mCocoaAUViewClass[j])CFRelease(i->mCocoaAUViewClass[j]);
            if(i->mCocoaAUViewBundleLocation)CFRelease(i->mCocoaAUViewBundleLocation);
            if(view){[self showPluginView:view controller:nil];return;}
        }
    }
    AVAudioUnit *captured=self.instrument;
    [self.instrument.AUAudioUnit requestViewControllerWithCompletionHandler:^(AUViewControllerBase *vc){dispatch_async(dispatch_get_main_queue(), ^{if(self.instrument==captured&&!self.pluginWindow)[self showPluginView:vc.view controller:vc];});}];
}
- (void)openMidi:(id)sender{
    (void)sender;NSOpenPanel *p=[NSOpenPanel openPanel];p.allowedFileTypes=@[@"mid",@"midi"];p.allowsMultipleSelection=NO;p.canChooseDirectories=NO;
    if([p runModal]!=NSModalResponseOK)return;
    NSData *d=[NSData dataWithContentsOfURL:p.URL];if(!d){[self message:@"Impossibile leggere il MIDI."];return;}
    try {if(!d.length)throw std::runtime_error("MIDI vuoto");auto b=(const uint8_t*)d.bytes;Midi m=read(Bytes(b,b+d.length));[self stop:nil];original=m;working=m;loaded=YES;self.sourceURL=p.URL;self.fileName.stringValue=p.URL.lastPathComponent;[self refreshTracks];[self rebuild];[self message:[NSString stringWithFormat:@"%lu tracce MIDI · %@ ",visibleTracks.size(),self.instrument?@"Pronto per riprodurre":@"Seleziona Kontakt o un altro AU"]];}catch(const std::exception&e){[self message:errorText(e)];}
}
- (void)refreshTracks{
    visibleTracks.clear();for(size_t i=0;i<working.tracks.size();i++)if(working.tracks[i].musical())visibleTracks.push_back(i);
    [self.table reloadData];if(!visibleTracks.empty()){[self.table selectRowIndexes:[NSIndexSet indexSetWithIndex:0] byExtendingSelection:NO];}
    self.exportButton.enabled=loaded;self.humanizeButton.enabled=loaded;self.resetButton.enabled=loaded;[self updateSelection];
}
- (NSInteger)numberOfRowsInTableView:(NSTableView*)v{(void)v;return visibleTracks.size();}
- (NSView*)tableView:(NSTableView*)v viewForTableColumn:(NSTableColumn*)column row:(NSInteger)row{
    (void)v;(void)column;if(row<0||row>=(NSInteger)visibleTracks.size())return nil;
    auto i=visibleTracks[row];auto&tr=working.tracks[i];NSString *name=tr.name().empty()?[NSString stringWithFormat:@"Traccia %lu",(unsigned long)i+1]:ns(tr.name());
    NSView *cell=[[NSView alloc]initWithFrame:NSMakeRect(0,0,205,34)];
    [cell addSubview:label(name,NSMakeRect(6,15,198,17),12,tr.muted?dim():ink(),NSFontWeightMedium)];
    NSString *route=tr.route<0?@"Orig.":[NSString stringWithFormat:@"CH %d",tr.route+1];
    [cell addSubview:label([NSString stringWithFormat:@"%@ · %lu note%@",route,tr.notes().size(),tr.muted?@" · Mute":@""],NSMakeRect(6,1,198,14),10,dim())];return cell;
}
- (NSInteger)selectedTrack{NSInteger i=self.table.selectedRow;return i>=0&&i<(NSInteger)visibleTracks.size()?(NSInteger)visibleTracks[i]:-1;}
- (void)tableViewSelectionDidChange:(NSNotification*)n{(void)n;[self updateSelection];}
- (void)updateSelection{
    NSInteger i=[self selectedTrack];self.roll.midi=loaded?&working:nullptr;self.roll.track=i;self.channel.enabled=i>=0;self.mute.enabled=i>=0;self.humanizeTrackButton.enabled=i>=0;
    if(i>=0){auto&tr=working.tracks[i];[self.channel selectItemAtIndex:tr.route+1];self.mute.state=tr.muted?NSControlStateValueOn:NSControlStateValueOff;self.trackTitle.stringValue=tr.name().empty()?@"Piano roll":[NSString stringWithFormat:@"Piano roll  ·  %@",ns(tr.name())];}
    [self.roll setNeedsDisplay:YES];
}
- (void)channelChanged:(id)sender{(void)sender;NSInteger i=[self selectedTrack];if(i<0)return;working.tracks[i].route=(int)self.channel.indexOfSelectedItem-1;[self rebuild];[self.table reloadData];[self updateSelection];}
- (void)muteChanged:(id)sender{(void)sender;NSInteger i=[self selectedTrack];if(i<0)return;working.tracks[i].muted=self.mute.state==NSControlStateValueOn;[self rebuild];[self.table reloadData];[self updateSelection];}
- (void)rebuild{
    [self stop:nil];self.sequence=nil;sequenceValid=NO;self.playButton.enabled=NO;
    if(!loaded||!self.instrument)return;
    try{
        self.sequence=[[AVAudioSequencer alloc]initWithAudioEngine:self.engine];NSError *err=nil;
        if(![self.sequence loadFromData:dataFor(working,true) options:AVMusicSequenceLoadSMF_PreserveTracks error:&err]){[self message:err.localizedDescription];return;}
        for(AVMusicTrack *tr in self.sequence.tracks)tr.destinationAudioUnit=self.instrument;
        sequenceValid=YES;self.playButton.enabled=YES;[self tick:nil];
    }catch(const std::exception&e){[self message:errorText(e)];}
}
- (void)humanize:(id)sender{
    (void)sender;if(!loaded)return;
    try{
        Humanize opt;opt.timingMs=self.timing.doubleValue;opt.velocity=self.velocity.doubleValue;opt.lengthPct=self.duration.doubleValue;opt.protectBelow=self.protect.state==NSControlStateValueOn?36:0;
        Midi next=ciapo::humanize(original,opt);for(size_t i=0;i<next.tracks.size();i++){next.tracks[i].route=working.tracks[i].route;next.tracks[i].muted=working.tracks[i].muted;}
        if([sender isKindOfClass:[NSButton class]]&&[(NSButton*)sender tag]==1){NSInteger selected=[self selectedTrack];if(selected<0)return;working.tracks[selected]=std::move(next.tracks[selected]);}else working=std::move(next);[self rebuild];[self.table reloadData];[self updateSelection];[self message:@"Umanizzazione applicata all'originale · Tempo, CC e altezze conservati"];
    }catch(const std::exception&e){[self message:errorText(e)];}
}
- (void)resetMidi:(id)sender{(void)sender;if(!loaded)return;for(size_t i=0;i<original.tracks.size();i++){original.tracks[i].route=working.tracks[i].route;original.tracks[i].muted=working.tracks[i].muted;}working=original;[self rebuild];[self.table reloadData];[self updateSelection];[self message:@"Note originali ripristinate · Instradamento mantenuto"];}
- (void)exportMidi:(id)sender{
    (void)sender;if(!loaded)return;NSSavePanel *p=[NSSavePanel savePanel];p.allowedFileTypes=@[@"mid"];p.nameFieldStringValue=[NSString stringWithFormat:@"%@ - Ciapo.mid",self.sourceURL.lastPathComponent.stringByDeletingPathExtension];
    if([p runModal]!=NSModalResponseOK)return;
    try {NSError *err=nil;if([dataFor(working,false) writeToURL:p.URL options:NSDataWritingAtomic error:&err])[self message:@"MIDI esportato · Tutte le tracce incluse (anche quelle in mute)."];else [self message:err.localizedDescription];}catch(const std::exception&e){[self message:errorText(e)];}
}
- (void)volumeChanged:(id)sender{(void)sender;self.engine.mainMixerNode.outputVolume=self.volume.floatValue;}
- (void)panic{
    if(!self.instrument)return;AudioUnit au=self.instrument.audioUnit;
    for(int c=0;c<16;c++){MusicDeviceMIDIEvent(au,0xb0|c,64,0,0);MusicDeviceMIDIEvent(au,0xb0|c,123,0,0);MusicDeviceMIDIEvent(au,0xb0|c,120,0,0);}
}
- (void)toggle:(id)sender{
    (void)sender;if(!loaded||!self.instrument||!sequenceValid)return;
    if(self.sequence.isPlaying){[self.sequence stop];[self panic];self.playButton.title=@"▶  Riproduci";return;}
    NSError *err=nil;if(!self.engine.isRunning&&![self.engine startAndReturnError:&err]){[self message:err.localizedDescription];return;}
    if(self.sequence.currentPositionInBeats>=double(working.end())/working.ppq)self.sequence.currentPositionInBeats=0;
    [self.sequence prepareToPlay];if([self.sequence startAndReturnError:&err]){self.playButton.title=@"❚❚  Pausa";[self message:@"Riproduzione in corso"];}else [self message:err.localizedDescription];
}
- (void)stop:(id)sender{(void)sender;[self.sequence stop];[self panic];if(self.sequence)self.sequence.currentPositionInBeats=0;self.roll.beat=0;self.playButton.title=@"▶  Riproduci";[self.roll setNeedsDisplay:YES];}
- (void)seek:(double)b{if(!loaded)return;if(self.sequence.isPlaying){[self.sequence stop];[self panic];self.playButton.title=@"▶  Riproduci";}if(self.sequence)self.sequence.currentPositionInBeats=b;self.roll.beat=b;[self.roll setNeedsDisplay:YES];}
- (void)tick:(NSTimer*)timer{
    (void)timer;if(!loaded)return;double b=self.sequence?self.sequence.currentPositionInBeats:self.roll.beat;
    if(self.sequence.isPlaying&&b>=double(working.end())/working.ppq+0.25){[self stop:nil];return;}
    self.roll.beat=b;[self.roll setNeedsDisplay:YES];double seconds=self.sequence?self.sequence.currentPositionInSeconds:0;
    self.counter.stringValue=[NSString stringWithFormat:@"%02d:%02d · %.1f beat",(int)seconds/60,(int)seconds%60,b+1];
    int tempo=working.tempoAt((Tick)(b*working.ppq));self.tempo.stringValue=[NSString stringWithFormat:@"%.1f BPM",60000000.0/tempo];
}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)app{(void)app;return YES;}
- (void)applicationWillTerminate:(NSNotification*)n{(void)n;[self.timer invalidate];[self stop:nil];[self.engine stop];}
@end

int main(int argc,const char *argv[]){(void)argc;(void)argv;@autoreleasepool{NSApplication *app=[NSApplication sharedApplication];[app setActivationPolicy:NSApplicationActivationPolicyRegular];Studio *delegate=[Studio new];app.delegate=delegate;[app run];}return 0;}
