#pragma once
// AppKit's default row highlight inherits the macOS blue accent. Keep the
// selection on a neutral graphite surface, with a quiet outline.
@interface CiapoTrackRow:NSTableRowView
@end
@implementation CiapoTrackRow
- (void)drawBackgroundInRect:(NSRect)dirty{(void)dirty;[rgb(34,38,43) setFill];NSRectFill(self.bounds);[rgb(57,61,65) setFill];NSRectFill(NSMakeRect(0,NSHeight(self.bounds)-1,NSWidth(self.bounds),1));}
- (void)drawSelectionInRect:(NSRect)dirty{(void)dirty;if(!self.selected)return;NSRect r=NSInsetRect(self.bounds,1,1);[rgb(60,64,68) setFill];[[NSBezierPath bezierPathWithRoundedRect:r xRadius:4 yRadius:4] fill];[rgb(103,108,109) setStroke];NSBezierPath*p=[NSBezierPath bezierPathWithRoundedRect:NSInsetRect(r,.5,.5) xRadius:4 yRadius:4];p.lineWidth=1;[p stroke];}
@end
// The native slider still performs tracking, accessibility and keyboard input;
// only its horizontal rail and thumb are drawn in the studio palette.
@interface CiapoTrackSliderCell:NSSliderCell
@end
@implementation CiapoTrackSliderCell
- (void)drawBarInside:(NSRect)rect flipped:(BOOL)flipped{(void)flipped;NSRect rail=NSMakeRect(NSMinX(rect)+4,NSMidY(rect)-1.5,MAX(1,NSWidth(rect)-8),3);[rgb(78,83,86) setFill];[[NSBezierPath bezierPathWithRoundedRect:rail xRadius:1.5 yRadius:1.5] fill];double f=(self.doubleValue-self.minValue)/MAX(.001,self.maxValue-self.minValue);rail.size.width*=std::clamp(f,0.,1.);[rgb(144,165,155) setFill];[[NSBezierPath bezierPathWithRoundedRect:rail xRadius:1.5 yRadius:1.5] fill];}
- (void)drawKnob:(NSRect)rect{NSRect r=NSMakeRect(NSMidX(rect)-4.5,NSMidY(rect)-4.5,9,9);[(self.enabled?rgb(211,211,205):rgb(112,114,113)) setFill];[[NSBezierPath bezierPathWithOvalInRect:r] fill];}
@end
static NSSlider* trackSlider(double value,double low,double high,id target,SEL action){NSSlider*v=[[NSSlider alloc]initWithFrame:NSZeroRect];v.cell=[[CiapoTrackSliderCell alloc]init];v.minValue=low;v.maxValue=high;v.doubleValue=value;v.target=target;v.action=action;v.continuous=YES;return v;}
@interface TrackTable:NSTableView
@property(nonatomic,copy) NSMenu*(^trackMenu)(NSInteger);
@end
@implementation TrackTable
- (NSMenu*)menuForEvent:(NSEvent*)e{NSInteger r=[self rowAtPoint:[self convertPoint:e.locationInWindow fromView:nil]];if(r>=0)[self selectRowIndexes:[NSIndexSet indexSetWithIndex:r] byExtendingSelection:NO];return self.trackMenu?self.trackMenu(r):[super menuForEvent:e];}
@end

@interface Canvas:NSView
@property(nonatomic,assign) Midi*midi;
@property(nonatomic,assign) const std::vector<size_t>*trackOrder;
@property(nonatomic,strong) NSDictionary<NSNumber*,NSString*>*trackIcons;
@property(nonatomic,strong) NSDictionary<NSNumber*,AudioClip*>*clips;
@property(nonatomic,strong) NSMutableDictionary<NSNumber*,NSNumber*>*heights;
@property(nonatomic) NSInteger track,selectionTrack;
@property(nonatomic) BOOL overview,scissors,pencil;
@property(nonatomic) double pianoGrid;
@property(nonatomic,copy) BOOL(^editPianoNote)(NSInteger,NSInteger,Tick,Tick,int,int,int,BOOL);
@property(nonatomic,copy) void(^auditionNote)(NSInteger,int,int,int,BOOL);
@property(nonatomic) double beat,selectionStart,selectionEnd,zoom,originBeat;
@property(nonatomic,copy) void(^seek)(double);
@property(nonatomic,copy) void(^selectTrack)(NSInteger);
@property(nonatomic,copy) void(^rangeChanged)(void);
@property(nonatomic,copy) void(^rowHeightChanged)(NSInteger);
@property(nonatomic,copy) void(^splitAt)(double);
@property(nonatomic,copy) NSMenu*(^regionMenu)(NSInteger);
@property(nonatomic,copy) void(^dropFiles)(NSArray<NSURL*>*,double,NSInteger);
@property(nonatomic,copy) void(^openRegionEditor)(NSInteger,double,double);
@property(nonatomic,copy) void(^moveAudioRegion)(NSInteger,NSInteger,double,double,double);
- (BOOL)isPiano;
- (double)span;
- (CGFloat)scale;
- (CGFloat)xBeat:(double)b;
- (CGFloat)pianoSY;
- (int)pianoPitchAt:(CGFloat)y;
- (NSRect)pianoRect:(const Note&)n;
- (BOOL)pianoMouseDownAt:(NSPoint)p clicks:(NSInteger)clicks modifiers:(NSEventModifierFlags)mod;
- (BOOL)pianoMouseDraggedAt:(NSPoint)p modifiers:(NSEventModifierFlags)mod;
- (BOOL)pianoMouseUp;
- (BOOL)hasSelectedPianoNote;
- (BOOL)deleteSelectedPianoNote;
- (void)cancelPianoInteraction;
- (void)clearPianoSelection;
- (void)resetView;
- (void)resizeRows;
- (CGFloat)rowHeight:(size_t)idx count:(size_t)count;
- (void)resizeSelected:(CGFloat)delta;
- (void)zoomBy:(double)factor anchor:(double)anchor;
- (void)fitTimeline;
- (void)clearRange;
- (BOOL)hasRange;
@end
@implementation Canvas {
    BOOL _dragging,_resizing,_moved,_movingAudio;
    NSInteger _moveSource,_moveTarget;double _moveStart,_moveEnd,_moveDestination;
    NSInteger _resizeTrack;
    CGFloat _initialY,_initialHeight,_pointerX;
    double _anchorBeat;
    BOOL _pitchReady,_pianoGesture,_pianoAdding,_pianoResizing,_pianoChanged,_pianoKeyHeld;
    int _pianoLo,_pianoHi,_auditionPitch,_auditionChannel,_auditionVelocity;
    NSInteger _noteTrack,_noteIndex,_auditionTrack;
    Note _selectedNote,_draft,_sourceNote;
    BOOL _selectedPiano;
    NSPoint _pianoDown;
    double _pitchScroll,_pianoOriginDown;
}
- (instancetype)initWithFrame:(NSRect)f{if((self=[super initWithFrame:f])){_heights=[NSMutableDictionary dictionary];_zoom=1;_track=-1;_selectionTrack=-1;_pianoGrid=.25;_noteTrack=-1;_noteIndex=-1;_auditionPitch=-1;_auditionTrack=-1;[self registerForDraggedTypes:@[NSPasteboardTypeFileURL]];}return self;}
- (BOOL)isFlipped{return YES;}
- (BOOL)acceptsFirstResponder{return YES;}
- (void)resetView{[self cancelPianoInteraction];[self clearPianoSelection];_pitchReady=NO;[self.heights removeAllObjects];self.zoom=1;self.originBeat=0;self.selectionTrack=-1;self.selectionStart=self.selectionEnd=0;[self resizeRows];}
@synthesize track=_track;
- (void)setTrack:(NSInteger)track{if(_track!=track){[self cancelPianoInteraction];[self clearPianoSelection];_pitchReady=NO;}_track=track;}
- (BOOL)isPiano{return self.midi&&self.track>=0&&self.track<(NSInteger)self.midi->tracks.size()&&!self.overview&&!self.clips[@(self.track)];}
- (void)initialPitchRange{
    if(_pitchReady||![self isPiano])return;_pitchReady=YES;auto notes=self.midi->tracks[self.track].notes();
    _pianoLo=48;_pianoHi=84;if(!notes.empty()){int lo=127,hi=0;for(auto&n:notes){lo=std::min(lo,n.pitch);hi=std::max(hi,n.pitch);}
        int span=std::clamp(hi-lo+9,24,128);_pianoLo=std::clamp((lo+hi-span+1)/2,0,128-span);_pianoHi=_pianoLo+span-1;}
}
- (CGFloat)pianoSY{[self initialPitchRange];return std::max<CGFloat>(.4,(self.bounds.size.height-40)/std::max(1,_pianoHi-_pianoLo+1));}
- (int)pianoPitchAt:(CGFloat)y{[self initialPitchRange];return std::clamp(_pianoHi-(int)floor((y-32)/[self pianoSY]),_pianoLo,_pianoHi);}
- (void)shiftPianoBy:(int)n{[self initialPitchRange];int span=_pianoHi-_pianoLo+1;_pianoLo=std::clamp(_pianoLo+n,0,128-span);_pianoHi=_pianoLo+span-1;[self setNeedsDisplay:YES];}
- (void)zoomPianoPitch:(int)n{[self initialPitchRange];int mid=(_pianoLo+_pianoHi)/2;int span=std::clamp(_pianoHi-_pianoLo+1+n,12,128);_pianoLo=std::clamp(mid-span/2,0,128-span);_pianoHi=_pianoLo+span-1;[self setNeedsDisplay:YES];}
- (NSRect)pianoRect:(const Note&)n{
    CGFloat x=[self xBeat:(double)n.start/self.midi->ppq],z=[self xBeat:(double)n.end/self.midi->ppq],sy=[self pianoSY];
    return NSMakeRect(x,32+(_pianoHi-n.pitch)*sy+std::min<CGFloat>(1,sy*.15),std::max<CGFloat>(2,z-x-1),std::max<CGFloat>(1,sy-std::min<CGFloat>(2,sy*.3)));
}
- (NSInteger)pianoHit:(NSPoint)p{
    if(![self isPiano]||p.x<[self left]||p.y<32)return -1;auto notes=self.midi->tracks[self.track].notes();int pitch=[self pianoPitchAt:p.y];
    for(NSInteger j=(NSInteger)notes.size()-1;j>=0;j--){auto&n=notes[j];if(n.pitch!=pitch)continue;NSRect r=[self pianoRect:n];if(p.x>=NSMinX(r)-1&&p.x<=NSMaxX(r)+1)return j;}return -1;
}
- (NSInteger)selectedPianoIndex{
    if(!_selectedPiano||_noteTrack!=self.track||![self isPiano])return -1;auto notes=self.midi->tracks[self.track].notes();
    for(size_t j=0;j<notes.size();j++)if(ciapo::edit::sameNote(notes[j],_selectedNote))return (NSInteger)j;return -1;
}
- (BOOL)hasSelectedPianoNote{return [self selectedPianoIndex]>=0;}
- (void)clearPianoSelection{_selectedPiano=NO;_noteTrack=-1;[self setNeedsDisplay:YES];}
- (void)selectPianoNote:(const Note&)n{_selectedPiano=YES;_noteTrack=self.track;_selectedNote=n;[self clearRange];[self setNeedsDisplay:YES];}
- (BOOL)deleteSelectedPianoNote{
    NSInteger j=[self selectedPianoIndex];if(j<0||!self.editPianoNote)return NO;Note n=_selectedNote;BOOL ok=self.editPianoNote(self.track,j,n.start,n.end-n.start,n.pitch,n.velocity,n.channel,YES);
    if(ok)[self clearPianoSelection];return ok;
}
- (void)stopPianoAudition{
    if(_auditionPitch>=0&&self.auditionNote)self.auditionNote(_auditionTrack,_auditionPitch,_auditionChannel,_auditionVelocity,NO);
    _auditionPitch=-1;_auditionTrack=-1;[self setNeedsDisplay:YES];
}
- (void)playPianoPitch:(int)p channel:(int)c velocity:(int)v{
    if(_auditionPitch==p&&_auditionChannel==c&&_auditionTrack==self.track)return;[self stopPianoAudition];_auditionPitch=p;_auditionChannel=c;_auditionVelocity=v;_auditionTrack=self.track;
    if(self.auditionNote)self.auditionNote(self.track,p,c,v,YES);[self setNeedsDisplay:YES];
}
- (void)cancelPianoInteraction{_pianoGesture=_pianoAdding=_pianoResizing=_pianoKeyHeld=NO;[self stopPianoAudition];}
- (BOOL)resignFirstResponder{[self cancelPianoInteraction];return [super resignFirstResponder];}
- (BOOL)pianoMouseDownAt:(NSPoint)p clicks:(NSInteger)clicks modifiers:(NSEventModifierFlags)mod{
    if(![self isPiano]||p.y<32||p.y>=self.bounds.size.height-8)return NO;[self initialPitchRange];int pitch=[self pianoPitchAt:p.y];
    if(p.x<[self left]){_pianoKeyHeld=YES;int ch=ciapo::edit::noteChannel(self.midi->tracks[self.track]);[self playPianoPitch:pitch channel:ch velocity:90];return YES;}
    if(self.scissors||(mod&NSEventModifierFlagShift))return NO;
    auto notes=self.midi->tracks[self.track].notes();NSInteger hit=[self pianoHit:p];_pianoDown=p;_pianoOriginDown=self.originBeat;_pianoChanged=NO;_noteIndex=hit;_pianoAdding=NO;_pianoResizing=NO;
    if(hit>=0){
        _sourceNote=notes[hit];_draft=_sourceNote;[self selectPianoNote:_sourceNote];_pianoGesture=YES;NSRect r=[self pianoRect:_sourceNote];
        _pianoResizing=NSWidth(r)>=12&&p.x>=NSMaxX(r)-std::min<CGFloat>(6,NSWidth(r)*.23);
        [self playPianoPitch:_sourceNote.pitch channel:_sourceNote.channel velocity:_sourceNote.velocity];return YES;
    }
    [self clearPianoSelection];
    if(!self.pencil&&clicks<2)return NO;
    if(!self.editPianoNote)return YES;
    double grid=(mod&NSEventModifierFlagOption)?0:self.pianoGrid;Tick start=std::min<Tick>(0xffffffe,ciapo::edit::pianoTick(self.midi->ppq,[self beatAt:p.x snap:NO],grid,YES));
    Tick len=std::max<Tick>(1,llround((self.pianoGrid>0?self.pianoGrid:.25)*self.midi->ppq));
    _draft={0,0,start,std::min<Tick>(0xfffffff,start+len),pitch,90,ciapo::edit::noteChannel(self.midi->tracks[self.track])};_sourceNote=_draft;
    _pianoAdding=_pianoGesture=YES;[self clearRange];[self playPianoPitch:pitch channel:_draft.channel velocity:_draft.velocity];[self setNeedsDisplay:YES];return YES;
}
- (BOOL)pianoMouseDraggedAt:(NSPoint)p modifiers:(NSEventModifierFlags)mod{
    if(_pianoKeyHeld){if([self isPiano]&&p.x<[self left]&&p.y>=32&&p.y<self.bounds.size.height-8)[self playPianoPitch:[self pianoPitchAt:p.y] channel:_auditionChannel velocity:90];else [self stopPianoAudition];return YES;}
    if(!_pianoGesture||![self isPiano])return NO;
    double grid=(mod&NSEventModifierFlagOption)?0:self.pianoGrid;
    if(fabs(p.x-_pianoDown.x)>2||fabs(p.y-_pianoDown.y)>2)_pianoChanged=YES;
    if(!_pianoChanged)return YES;
    if(p.x>self.bounds.size.width-9&&self.zoom>1){self.originBeat+=std::max(.03,8/[self scale]);[self clampOrigin];}
    else if(p.x<[self left]+3&&self.zoom>1){self.originBeat-=std::max(.03,8/[self scale]);[self clampOrigin];}
    if(!_pianoAdding&&!_pianoResizing){if(p.y<36)[self shiftPianoBy:1];else if(p.y>self.bounds.size.height-10)[self shiftPianoBy:-1];}
    if(_pianoAdding||_pianoResizing){Tick end=ciapo::edit::pianoTick(self.midi->ppq,[self beatAt:p.x snap:NO],grid);_draft.end=std::clamp<Tick>(end,_draft.start+1,0xfffffff);}
    else{
        // For a pure vertical transposition, preserve exact unquantized timing.
        if(fabs(p.x-_pianoDown.x)>2||fabs(self.originBeat-_pianoOriginDown)>1e-6){double beat=(double)_sourceNote.start/self.midi->ppq+(p.x-_pianoDown.x)/[self scale]+self.originBeat-_pianoOriginDown;Tick len=_sourceNote.end-_sourceNote.start;_draft.start=std::min<Tick>(ciapo::edit::pianoTick(self.midi->ppq,beat,grid),0xfffffff-len);_draft.end=_draft.start+len;}
        else{_draft.start=_sourceNote.start;_draft.end=_sourceNote.end;}
        _draft.pitch=[self pianoPitchAt:p.y];[self playPianoPitch:_draft.pitch channel:_draft.channel velocity:_draft.velocity];
    }
    [self setNeedsDisplay:YES];return YES;
}
- (BOOL)pianoMouseUp{
    if(_pianoKeyHeld){_pianoKeyHeld=NO;[self stopPianoAudition];return YES;}
    if(!_pianoGesture)return NO;
    BOOL adding=_pianoAdding,changed=_pianoChanged;Note draft=_draft;NSInteger idx=_noteIndex;_pianoGesture=_pianoAdding=_pianoResizing=NO;[self stopPianoAudition];
    if([self isPiano]&&self.editPianoNote&&(adding||(changed&&!ciapo::edit::sameNote(draft,_sourceNote)))){
        if(self.editPianoNote(self.track,adding?-1:idx,draft.start,draft.end-draft.start,draft.pitch,draft.velocity,draft.channel,NO))[self selectPianoNote:draft];
    }
    [self setNeedsDisplay:YES];return YES;
}
- (std::vector<size_t>)rows{if(self.trackOrder)return *self.trackOrder;std::vector<size_t>a;if(self.midi)for(size_t i=0;i<self.midi->tracks.size();i++)if(self.midi->tracks[i].musical())a.push_back(i);return a;}
- (CGFloat)left{ return self.overview?124:50; }
- (CGFloat)rowHeight:(size_t)idx count:(size_t)count {NSNumber*n=self.heights[@(idx)];return n?std::clamp<CGFloat>(n.doubleValue,44,340):count==1?148:self.clips[@(idx)]?116:108;}
- (CGFloat)viewportHeight {return std::max<CGFloat>(80,self.enclosingScrollView?self.enclosingScrollView.contentSize.height:self.bounds.size.height);}
- (void)resizeRows{
    if(!self.enclosingScrollView)return;CGFloat h=[self viewportHeight];if(self.overview){auto rows=[self rows];CGFloat total=32;for(size_t i:rows)total+=[self rowHeight:i count:rows.size()];h=std::max(h,total+16);}CGFloat w=std::max<CGFloat>(100,self.enclosingScrollView.contentSize.width);
    if(fabs(self.frame.size.height-h)>.5||fabs(self.frame.size.width-w)>.5){[self setFrameSize:NSMakeSize(w,h)];[self.window invalidateCursorRectsForView:self];}[self setNeedsDisplay:YES];
}
- (void)resizeSelected:(CGFloat)delta{if([self isPiano]){[self zoomPianoPitch:delta>0?-12:12];return;}if(self.track<0)return;auto rows=[self rows];CGFloat h=[self rowHeight:self.track count:rows.size()];self.heights[@(self.track)]=@(std::clamp<CGFloat>(h+delta,44,340));[self resizeRows];if(self.overview&&self.rowHeightChanged)self.rowHeightChanged(self.track);}
- (double)totalBeats {return self.midi?std::max(4.,ceil(((double)self.midi->end()/self.midi->ppq+0.001)/4)*4)+([self isPiano]?4:0):4;}
- (double)span {return std::max(1.,[self totalBeats]/std::max(1.,self.zoom));}
- (double)scale{return std::max(1.,self.bounds.size.width-[self left]-12)/[self span];}
- (double)xBeat:(double)b{return [self left]+(b-self.originBeat)*[self scale];}
- (double)beatAt:(CGFloat)x snap:(BOOL)snap{double b=std::clamp(self.originBeat+(x-[self left])/[self scale],0.,[self totalBeats]);return snap?std::round(b*4)/4:b;}
- (void)clampOrigin{self.originBeat=std::clamp(self.originBeat,0.,std::max(0.,[self totalBeats]-[self span]));}
- (void)zoomBy:(double)factor anchor:(double)anchor{double oldSpan=[self span],fraction=std::clamp((anchor-self.originBeat)/oldSpan,0.,1.);self.zoom=std::clamp(self.zoom*factor,1.,64.);self.originBeat=anchor-fraction*[self span];[self clampOrigin];[self setNeedsDisplay:YES];}
- (void)fitTimeline{self.zoom=1;self.originBeat=0;[self setNeedsDisplay:YES];}
- (void)scrollWheel:(NSEvent*)e{
    NSPoint p=[self convertPoint:e.locationInWindow fromView:nil];
    if(e.modifierFlags&NSEventModifierFlagOption){[self zoomBy:exp(-e.scrollingDeltaY*.035) anchor:[self beatAt:p.x snap:NO]];return;}
    if(fabs(e.scrollingDeltaX)>fabs(e.scrollingDeltaY)||(e.modifierFlags&NSEventModifierFlagShift)){self.originBeat+=(fabs(e.scrollingDeltaX)>.01?e.scrollingDeltaX:e.scrollingDeltaY)/[self scale];[self clampOrigin];[self setNeedsDisplay:YES];return;}
    if([self isPiano]){_pitchScroll+=e.scrollingDeltaY*(e.hasPreciseScrollingDeltas?.16:1.);int n=(int)_pitchScroll;if(n){_pitchScroll-=n;[self shiftPianoBy:n];}return;}[super scrollWheel:e];
}
- (void)magnifyWithEvent:(NSEvent*)e{NSPoint p=[self convertPoint:e.locationInWindow fromView:nil];[self zoomBy:std::max(.5,1+e.magnification) anchor:[self beatAt:p.x snap:NO]];}
- (BOOL)hasRange{return self.selectionTrack>=0&&fabs(self.selectionEnd-self.selectionStart)>1e-5;}
- (void)clearRange{self.selectionTrack=-1;self.selectionStart=self.selectionEnd=0;if(self.rangeChanged)self.rangeChanged();[self setNeedsDisplay:YES];}
- (NSInteger)rowAt:(CGFloat)y edge:(BOOL*)edge {if(edge)*edge=NO;if(!self.overview)return self.track;auto rows=[self rows];CGFloat top=32;for(size_t i:rows){CGFloat h=[self rowHeight:i count:rows.size()];if(y>=top&&y<=top+h){if(edge)*edge=(top+h-y<=6);return i;}top+=h;}return -1;}
- (void)resetCursorRects{[super resetCursorRects];if(!self.overview)return;auto rows=[self rows];CGFloat y=32;for(size_t i:rows){y+=[self rowHeight:i count:rows.size()];[self addCursorRect:NSMakeRect(0,y-6,self.bounds.size.width,6) cursor:NSCursor.resizeUpDownCursor];}}
- (void)paintWave:(AudioClip*)c clock:(const TempoClock&)clock y:(CGFloat)y h:(CGFloat)h {
    double rate=c.file.processingFormat.sampleRate;CGFloat l=[self left],w=self.bounds.size.width;
    BOOL mono=c.file.processingFormat.channelCount==1;
    for(auto&r:c->regions){
        double t0=r.at,t1=r.end(rate);if(t1<=0)continue;
        CGFloat x0=[self xBeat:clock.beat(std::max(0.,t0))],x1=[self xBeat:clock.beat(t1)];
        NSRect q=NSIntersectionRect(NSMakeRect(x0+1,y+3,std::max<CGFloat>(1,x1-x0-2),h-6),NSMakeRect(l,y,w-l,h));if(NSIsEmptyRect(q))continue;
        [rgb(39,70,88)setFill];[[NSBezierPath bezierPathWithRoundedRect:q xRadius:4 yRadius:4]fill];
        [rgb(81,126,150)setStroke];[[NSBezierPath bezierPathWithRoundedRect:q xRadius:4 yRadius:4]stroke];
        [NSGraphicsContext saveGraphicsState];NSRectClip(q);
        CGFloat header=h>=65?17:0,gap=4,laneTop=NSMinY(q)+header+3,laneHeight=std::max<CGFloat>(2,(NSHeight(q)-header-6-gap)/2);
        CGFloat innerX=NSMinX(q)+2,innerW=std::max<CGFloat>(0,NSWidth(q)-4);
        for(int ch=0;ch<2;ch++){
            CGFloat row=laneTop+ch*(laneHeight+gap),center=row+laneHeight/2;
            [(ch==0?rgb(27,52,68):rgb(30,57,73))setFill];NSRectFill(NSMakeRect(innerX,row,innerW,laneHeight));
            [[rgb(117,161,182) colorWithAlphaComponent:.38]setFill];NSRectFillUsingOperation(NSMakeRect(innerX,center,innerW,.65),NSCompositingOperationSourceOver);
            const auto&peaks=c->channelPeaks[ch];if(peaks.empty()||c.file.length<=0)continue;
            size_t first=std::min(peaks.size()-1,(size_t)((long double)r.first*peaks.size()/c.file.length));
            size_t last=std::min(peaks.size()-1,(size_t)((long double)(r.first+r.count)*peaks.size()/c.file.length));
            [(ch==0?rgb(134,211,239):rgb(113,190,224))setStroke];NSBezierPath*wave=[NSBezierPath bezierPath];wave.lineWidth=1.05;
            for(size_t k=first;k<=last;k++){
                double frame=std::clamp(k*(double)c.file.length/peaks.size(),(double)r.first,(double)(r.first+r.count));
                double at=t0+(frame-r.first)/rate;if(at<0)continue;CGFloat x=[self xBeat:clock.beat(at)];if(x<NSMinX(q)||x>NSMaxX(q))continue;
                CGFloat amp=std::max<CGFloat>(.35,peaks[k]*(laneHeight*.46));[wave moveToPoint:NSMakePoint(x,center-amp)];[wave lineToPoint:NSMakePoint(x,center+amp)];
            }[wave stroke];
            if(laneHeight>=12&&innerW>=22){
                NSRect tag=NSMakeRect(innerX+2,row+1,15,std::min<CGFloat>(13,laneHeight-2));[rgb(23,43,56)setFill];[[NSBezierPath bezierPathWithRoundedRect:tag xRadius:2 yRadius:2]fill];
                [(ch==0?@"L":@"R")drawAtPoint:NSMakePoint(tag.origin.x+4,tag.origin.y)withAttributes:@{NSFontAttributeName:[NSFont monospacedSystemFontOfSize:9 weight:NSFontWeightSemibold],NSForegroundColorAttributeName:rgb(200,231,245)}];
            }
        }
        if(header&&NSWidth(q)>50){
            NSString*name=mono?[c.name stringByAppendingString:@" · mono"]:c.name;
            [name drawInRect:NSMakeRect(NSMinX(q)+7,NSMinY(q)+2,NSWidth(q)-14,15) withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:10 weight:NSFontWeightSemibold],NSForegroundColorAttributeName:rgb(200,231,245)}];
        }
        [NSGraphicsContext restoreGraphicsState];
    }
}
- (void)drawSelectionFor:(NSInteger)idx y:(CGFloat)y h:(CGFloat)h{
    if(![self hasRange]||self.selectionTrack!=idx)return;CGFloat a=[self xBeat:std::min(self.selectionStart,self.selectionEnd)],b=[self xBeat:std::max(self.selectionStart,self.selectionEnd)];NSRect r=NSIntersectionRect(NSMakeRect(a,y,b-a,h),NSMakeRect([self left],y,self.bounds.size.width-[self left],h));if(NSIsEmptyRect(r))return;
    [[rgb(248,196,112) colorWithAlphaComponent:.15]setFill];NSRectFillUsingOperation(r,NSCompositingOperationSourceOver);[rgb(248,196,112)setStroke];NSBezierPath*p=[NSBezierPath bezierPathWithRect:NSInsetRect(r,.5,.5)];p.lineWidth=1.25;[p stroke];
}
- (void)drawRect:(NSRect)dirty{
    (void)dirty;CGFloat w=self.bounds.size.width,h=self.bounds.size.height,l=[self left],top=32,sx=[self scale];[rgb(22,26,32)setFill];NSRectFill(self.bounds);
    if(!self.midi||self.track<0||self.track>=(NSInteger)self.midi->tracks.size()){[@"Apri o aggiungi una traccia MIDI o audio" drawAtPoint:NSMakePoint(28,66) withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:15],NSForegroundColorAttributeName:dim()}];return;}
    [self clampOrigin];Midi&m=*self.midi;TempoClock clock(m);NSDictionary*sm=@{NSFontAttributeName:[NSFont monospacedDigitSystemFontOfSize:10 weight:NSFontWeightMedium],NSForegroundColorAttributeName:dim()};
    if(self.overview){
        auto rows=[self rows];CGFloat y=top;for(size_t j=0;j<rows.size();j++){size_t i=rows[j];CGFloat rh=[self rowHeight:i count:rows.size()];NSColor*c=trackColor(j);[(i==(size_t)self.track?rgb(60,64,68):rgb(34,38,43))setFill];NSRectFill(NSMakeRect(0,y,w,rh-1));[(i==(size_t)self.track?rgb(60,64,68):rgb(39,43,48))setFill];NSRectFill(NSMakeRect(0,y,l-1,rh-1));[c setFill];NSRectFill(NSMakeRect(4,y+7,3,rh-14));
            [[NSString stringWithFormat:@"%@ %@",self.trackIcons[@(i)]?: (self.clips[@(i)]?@"〰":@"♪"),trackName(m,i)] drawInRect:NSMakeRect(12,y+9,l-18,18)withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:11 weight:NSFontWeightSemibold],NSForegroundColorAttributeName:ink()}];NSString*type=self.clips[@(i)]?(self.clips[@(i)].file.processingFormat.channelCount==1?@"AUDIO · MONO":@"AUDIO · STEREO"):@"MIDI";[type drawAtPoint:NSMakePoint(12,y+29) withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:9 weight:NSFontWeightMedium],NSForegroundColorAttributeName:dim()}];
            AudioClip*clip=self.clips[@(i)];if(clip)[self paintWave:clip clock:clock y:y h:rh];else{
                auto notes=m.tracks[i].notes();auto cuts=ciapo::region::boundaries(m.tracks[i]);int low=127,high=0;for(auto&n:notes){low=std::min(low,n.pitch);high=std::max(high,n.pitch);}if(high-low<12){low=std::max(0,low-6);high=std::min(127,high+6);}double range=std::max(12,high-low);
                [NSGraphicsContext saveGraphicsState];NSRectClip(NSMakeRect(l,y,w-l,rh));for(size_t k=1;k<cuts.size();k++){CGFloat a=[self xBeat:(double)cuts[k-1]/m.ppq],b=[self xBeat:(double)cuts[k]/m.ppq];if(b<=a)continue;NSRect q=NSMakeRect(a+1,y+3,std::max<CGFloat>(1,b-a-2),rh-6);[[c colorWithAlphaComponent:.16]setFill];NSRectFillUsingOperation(q,NSCompositingOperationSourceOver);[[c colorWithAlphaComponent:.55]setStroke];[[NSBezierPath bezierPathWithRoundedRect:q xRadius:4 yRadius:4]stroke];if(b-a>85&&rh>60&&a>=l)[trackName(m,i) drawInRect:NSMakeRect(a+7,y+7,b-a-14,15)withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:10 weight:NSFontWeightMedium],NSForegroundColorAttributeName:c}];}
                for(auto&n:notes){CGFloat x=[self xBeat:(double)n.start/m.ppq],xx=[self xBeat:(double)n.end/m.ppq],ny=y+20+(high-n.pitch)/range*std::max<CGFloat>(5,rh-28);if(xx<l||x>w)continue;[[c colorWithAlphaComponent:.56+.4*n.velocity/127.]setFill];NSRectFillUsingOperation(NSMakeRect(x,ny,std::max<CGFloat>(1.4,xx-x),std::clamp<CGFloat>(rh/48,1.5,4)),NSCompositingOperationSourceOver);}
                [NSGraphicsContext restoreGraphicsState];
            }[self drawSelectionFor:i y:y h:rh-1];[rgb(68,75,84)setFill];NSRectFill(NSMakeRect(l/2-9,y+rh-4,18,2));y+=rh;}
    }else if(self.clips[@(self.track)]){[self paintWave:self.clips[@(self.track)] clock:clock y:top h:h-top-8];[self drawSelectionFor:self.track y:top h:h-top-8];}
    else{
        auto notes=m.tracks[self.track].notes();[self initialPitchRange];CGFloat sy=[self pianoSY];
        for(int k=_pianoLo;k<=_pianoHi;k++){
            CGFloat y=top+(_pianoHi-k)*sy;int pc=k%12;bool black=pc==1||pc==3||pc==6||pc==8||pc==10;
            [(black?rgb(27,32,39):rgb(36,42,49))setFill];NSRectFill(NSMakeRect(l,y,w-l,sy-.5));
            [(_auditionPitch==k?accent():black?rgb(48,53,60):rgb(181,188,193))setFill];NSRectFill(NSMakeRect(0,y,l-2,sy-.5));
            if(pc==0&&sy>=8)[[NSString stringWithFormat:@"C%d",k/12-1]drawAtPoint:NSMakePoint(5,y+1)withAttributes:@{NSFontAttributeName:[NSFont monospacedDigitSystemFontOfSize:9 weight:NSFontWeightSemibold],NSForegroundColorAttributeName:rgb(24,28,34)}];
        }
        [NSGraphicsContext saveGraphicsState];NSRectClip(NSMakeRect(l,top,w-l,h-top-8));
        if(self.pianoGrid>0&&sx*self.pianoGrid>=11){double delta=self.pianoGrid;for(double b=ceil(self.originBeat/delta)*delta;b<=self.originBeat+[self span];b+=delta){[[rgb(92,105,117) colorWithAlphaComponent:.15]setFill];NSRectFillUsingOperation(NSMakeRect([self xBeat:b],top,.5,h-top),NSCompositingOperationSourceOver);}}
        NSInteger selected=[self selectedPianoIndex];
        for(size_t j=0;j<notes.size();j++){auto&n=notes[j];if(n.pitch<_pianoLo||n.pitch>_pianoHi)continue;if(_pianoGesture&&!_pianoAdding&&(NSInteger)j==_noteIndex&&_pianoChanged)continue;NSRect r=[self pianoRect:n];BOOL sel=(NSInteger)j==selected;[(sel?rgb(247,195,112):[accent() colorWithAlphaComponent:.38+.62*n.velocity/127.])setFill];[[NSBezierPath bezierPathWithRoundedRect:r xRadius:1.5 yRadius:1.5]fill];if(sel&&NSWidth(r)>12){[rgb(102,79,45)setFill];NSRectFill(NSMakeRect(NSMaxX(r)-4,NSMinY(r)+1,2,std::max<CGFloat>(1,NSHeight(r)-2)));}}
        if(_pianoGesture&&(_pianoAdding||_pianoChanged)){NSRect r=[self pianoRect:_draft];[[rgb(247,195,112) colorWithAlphaComponent:.8]setFill];[[NSBezierPath bezierPathWithRoundedRect:r xRadius:1.5 yRadius:1.5]fill];[ink() setStroke];[[NSBezierPath bezierPathWithRect:r]stroke];}
        [NSGraphicsContext restoreGraphicsState];[self drawSelectionFor:self.track y:top h:h-top];
    }
    // Time grid remains subordinate to the waveform and notes.
    double stride=std::max(4.,ceil(52./(4*sx))*4);double from=ceil(self.originBeat/stride)*stride;
    [rgb(24,28,34)setFill];NSRectFill(NSMakeRect(0,0,w,top-1));for(double b=from;b<=self.originBeat+[self span]+1e-6;b+=stride){CGFloat x=[self xBeat:b];[[rgb(92,105,117) colorWithAlphaComponent:.3]setFill];NSRectFillUsingOperation(NSMakeRect(x,top,.7,h-top),NSCompositingOperationSourceOver);[[NSString stringWithFormat:@"%.0f",b+1]drawAtPoint:NSMakePoint(x+4,10)withAttributes:sm];}
    if(sx>24){for(double b=ceil(self.originBeat);b<self.originBeat+[self span];b+=1){if(fmod(b,4.)==0)continue;[[rgb(92,105,117) colorWithAlphaComponent:.16]setFill];NSRectFillUsingOperation(NSMakeRect([self xBeat:b],top,.5,h-top),NSCompositingOperationSourceOver);}}
    CGFloat px=[self xBeat:self.beat];if(px>=l&&px<=w){[rgb(245,184,108)setFill];NSRectFill(NSMakeRect(px,top-5,1.6,h-top+5));}
}
- (NSArray<NSURL*>*)dragURLs:(id<NSDraggingInfo>)sender{
    return [sender.draggingPasteboard readObjectsForClasses:@[[NSURL class]] options:@{NSPasteboardURLReadingFileURLsOnlyKey:@YES}]?:@[];
}
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender{return self.dropFiles&&[self dragURLs:sender].count?NSDragOperationCopy:NSDragOperationNone;}
- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)sender{return [self draggingEntered:sender];}
- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender{
    NSArray<NSURL*>*urls=[self dragURLs:sender];if(!self.dropFiles||!urls.count)return NO;
    NSPoint p=[self convertPoint:sender.draggingLocation fromView:nil];double b=self.midi?[self beatAt:p.x snap:YES]:0;
    self.dropFiles(urls,b,[self rowAt:p.y edge:NULL]);return YES;
}
- (void)mouseDown:(NSEvent*)e{
    if(!self.midi)return;[self.window makeFirstResponder:self];NSPoint p=[self convertPoint:e.locationInWindow fromView:nil];
    if([self pianoMouseDownAt:p clicks:e.clickCount modifiers:e.modifierFlags])return;
    if([self isPiano]&&p.y>=32&&p.x>=[self left])[self clearPianoSelection];
    BOOL edge=NO;NSInteger idx=[self rowAt:p.y edge:&edge];if(idx>=0&&self.selectTrack&&!([self isPiano]&&idx==self.track))self.selectTrack(idx);
    if(self.overview&&edge&&idx>=0){_resizing=YES;_resizeTrack=idx;_initialY=p.y;_initialHeight=[self rowHeight:idx count:([self rows]).size()];return;}
    if(p.x<[self left])return;double b=[self beatAt:p.x snap:!(e.modifierFlags&NSEventModifierFlagOption)];
    if(self.scissors&&idx>=0){if(self.splitAt)self.splitAt(b);return;}if(p.y<32){[self clearRange];if(self.seek)self.seek(b);return;}if(idx<0)return;
    if(e.clickCount>=2){double a=0,z=[self totalBeats];AudioClip*c=self.clips[@(idx)];if(c){TempoClock clock(*self.midi);double sec=clock.seconds(b);BOOL found=NO;for(auto&r:c->regions)if(sec>=r.at&&sec<r.end(c.file.processingFormat.sampleRate)){a=clock.beat(std::max(0.,r.at));z=clock.beat(r.end(c.file.processingFormat.sampleRate));found=YES;break;}if(!found){[self clearRange];return;}}
        else{auto bounds=ciapo::region::boundaries(self.midi->tracks[idx]);Tick tick=llround(b*self.midi->ppq);auto next=std::upper_bound(bounds.begin(),bounds.end(),tick);if(next==bounds.end()||next==bounds.begin()){[self clearRange];return;}a=(double)*std::prev(next)/self.midi->ppq;z=(double)*next/self.midi->ppq;}
        self.selectionTrack=idx;self.selectionStart=a;self.selectionEnd=z;if(self.rangeChanged)self.rangeChanged();[self setNeedsDisplay:YES];if(self.overview&&self.openRegionEditor)self.openRegionEditor(idx,a,z);return;}
    if(self.moveAudioRegion&&self.clips[@(idx)]&&!(e.modifierFlags&NSEventModifierFlagShift)){
        AudioClip*c=self.clips[@(idx)];TempoClock clock(*self.midi);double sec=clock.seconds([self beatAt:p.x snap:NO]);
        for(auto&r:c->regions)if(sec>=r.at&&sec<r.end(c.file.processingFormat.sampleRate)){
            _movingAudio=YES;_moved=NO;_moveSource=idx;_moveTarget=idx;_moveStart=clock.beat(std::max(0.,r.at));_moveEnd=clock.beat(r.end(c.file.processingFormat.sampleRate));_moveDestination=_moveStart;_anchorBeat=b;_pointerX=p.x;
            self.selectionTrack=idx;self.selectionStart=_moveStart;self.selectionEnd=_moveEnd;if(self.rangeChanged)self.rangeChanged();[self setNeedsDisplay:YES];return;
        }
    }
    _dragging=YES;_moved=NO;_pointerX=p.x;_anchorBeat=b;self.selectionTrack=idx;self.selectionStart=b;self.selectionEnd=b;if(self.rangeChanged)self.rangeChanged();
}
- (void)mouseDragged:(NSEvent*)e{NSPoint p=[self convertPoint:e.locationInWindow fromView:nil];if([self pianoMouseDraggedAt:p modifiers:e.modifierFlags])return;if(_movingAudio){
    if(fabs(p.x-_pointerX)>3)_moved=YES;
    _moveTarget=[self rowAt:p.y edge:NULL];double beat=[self beatAt:p.x snap:!(e.modifierFlags&NSEventModifierFlagOption)];
    _moveDestination=std::max(0.,_moveStart+beat-_anchorBeat);
    self.selectionTrack=_moveTarget>=0?_moveTarget:_moveSource;self.selectionStart=_moveDestination;self.selectionEnd=_moveDestination+_moveEnd-_moveStart;
    if(self.rangeChanged)self.rangeChanged();[self setNeedsDisplay:YES];return;
    }if(_resizing){self.heights[@(_resizeTrack)]=@(std::clamp<CGFloat>(_initialHeight+p.y-_initialY,44,340));[self resizeRows];if(self.rowHeightChanged)self.rowHeightChanged(_resizeTrack);[self.window invalidateCursorRectsForView:self];return;}if(!_dragging)return;if(fabs(p.x-_pointerX)>3)_moved=YES;self.selectionEnd=[self beatAt:p.x snap:!(e.modifierFlags&NSEventModifierFlagOption)];if(self.rangeChanged)self.rangeChanged();[self setNeedsDisplay:YES];}
- (void)mouseUp:(NSEvent*)e{(void)e;if([self pianoMouseUp])return;if(_movingAudio){_movingAudio=NO;if(_moved&&self.moveAudioRegion)self.moveAudioRegion(_moveSource,_moveTarget,_moveStart,_moveEnd,_moveDestination);else{[self clearRange];if(self.seek)self.seek(_anchorBeat);}return;}if(_resizing){_resizing=NO;return;}if(!_dragging)return;_dragging=NO;if(!_moved||![self hasRange]){[self clearRange];if(self.seek)self.seek(_anchorBeat);}else if(self.rangeChanged)self.rangeChanged();}
- (NSMenu*)menuForEvent:(NSEvent*)e{NSPoint p=[self convertPoint:e.locationInWindow fromView:nil];NSInteger idx=[self rowAt:p.y edge:NULL];if(idx>=0&&self.selectTrack)self.selectTrack(idx);if(idx>=0&&self.selectionTrack!=idx)[self clearRange];return self.regionMenu?self.regionMenu(idx):nil;}
@end

