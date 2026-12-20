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
@property(nonatomic,copy) void(^trackToggle)(NSInteger);
@end
@implementation TrackTable
- (void)mouseDown:(NSEvent*)e{if((e.modifierFlags&NSEventModifierFlagControl)&&self.trackToggle){NSInteger r=[self rowAtPoint:[self convertPoint:e.locationInWindow fromView:nil]];if(r>=0){self.trackToggle(r);return;}}[super mouseDown:e];}
- (NSMenu*)menuForEvent:(NSEvent*)e{NSInteger r=[self rowAtPoint:[self convertPoint:e.locationInWindow fromView:nil]];if(r>=0&&(e.modifierFlags&NSEventModifierFlagControl)&&self.trackToggle){self.trackToggle(r);return nil;}if(r>=0&&![self.selectedRowIndexes containsIndex:r])[self selectRowIndexes:[NSIndexSet indexSetWithIndex:r] byExtendingSelection:NO];return self.trackMenu?self.trackMenu(r):[super menuForEvent:e];}
@end

@interface Canvas:NSView
@property(nonatomic,assign) Midi*midi;
@property(nonatomic,assign) const std::vector<size_t>*trackOrder;
@property(nonatomic,assign) const std::set<size_t>*arrangementSelection;
@property(nonatomic,copy) void(^selectTracks)(const std::set<size_t>&,NSInteger);
@property(nonatomic,strong) NSDictionary<NSNumber*,NSString*>*trackIcons;
@property(nonatomic,strong) NSDictionary<NSNumber*,AudioClip*>*clips;
@property(nonatomic,strong) NSMutableDictionary<NSNumber*,NSNumber*>*heights;
@property(nonatomic) NSInteger track,selectionTrack;
@property(nonatomic) BOOL overview,scissors,pencil;
@property(nonatomic) double pianoGrid;
@property(nonatomic,copy) BOOL(^editPianoNote)(NSInteger,NSInteger,Tick,Tick,int,int,int,BOOL);
@property(nonatomic,copy) BOOL(^editPianoNotes)(NSInteger,const std::vector<size_t>&,const std::vector<Note>&);
@property(nonatomic,copy) NSMenu*(^pianoMenu)(void);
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
- (BOOL)arrangementMouseDownAt:(NSPoint)p clicks:(NSInteger)clicks modifiers:(NSEventModifierFlags)mod;
- (BOOL)arrangementMouseDraggedAt:(NSPoint)p;
- (BOOL)arrangementMouseUp;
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
- (std::vector<size_t>)selectedPianoIndices;
- (void)selectPianoNotes:(const std::vector<Note>&)notes;
- (void)selectAllPianoNotes;
- (BOOL)applyPianoNotes:(const std::vector<size_t>&)indices replacing:(const std::vector<Note>&)notes;
- (BOOL)splitPianoNotesAt:(Tick)tick indices:(const std::vector<size_t>&)indices;
- (BOOL)nudgePianoBy:(int)semitones ticks:(Tick)ticks;
- (void)fitPianoSelection;
- (CGFloat)velocityTop;
- (CGFloat)velocityY:(int)value;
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
    BOOL _dragging,_resizing,_moved,_movingAudio,_arrangeGesture,_arrangeMoved,_arrangeExtend,_arrangeToggle;
    NSPoint _arrangeDown,_arrangeEnd;
    NSInteger _arrangePrimary;
    std::set<size_t> _arrangeBase,_arrangeIDs;
    NSInteger _moveSource,_moveTarget;double _moveStart,_moveEnd,_moveDestination;
    NSInteger _resizeTrack;
    CGFloat _initialY,_initialHeight,_pointerX;
    double _anchorBeat;
    BOOL _pitchReady,_scissorGesture,_velocityBrush,_velocityPreviewOnly,_pianoGesture,_pianoAdding,_pianoResizing,_pianoChanged,_pianoKeyHeld,_pianoMarquee,_velocityGesture,_resizeStart,_collapseOnClick;
    int _pianoLo,_pianoHi,_auditionPitch,_auditionChannel,_auditionVelocity;
    NSInteger _noteTrack,_noteIndex,_auditionTrack;
    Note _draft,_sourceNote;
    std::vector<Note> _selectedNotes,_pianoSources,_pianoDrafts,_marqueeBase;
    std::vector<size_t> _pianoIndices;
    NSPoint _pianoDown,_marqueeEnd;
    int _velocityAnchor;
    NSInteger _velocityHitIndex;
    std::vector<Note> _strokeNotes;
    std::map<size_t,int> _velocityEdits;
    std::map<size_t,Tick> _scissorCuts;
    NSPoint _strokeLast;
    NSUInteger _auditionGeneration;
    double _lastVelocityAudition;
    Note _lastVelocityNote;
    double _pitchScroll,_pianoOriginDown;
}
- (instancetype)initWithFrame:(NSRect)f{if((self=[super initWithFrame:f])){_heights=[NSMutableDictionary dictionary];_zoom=1;_track=-1;_selectionTrack=-1;_pianoGrid=.25;_noteTrack=-1;_noteIndex=-1;_auditionPitch=-1;_auditionTrack=-1;[self registerForDraggedTypes:@[NSPasteboardTypeFileURL]];}return self;}
- (BOOL)isFlipped{return YES;}
- (BOOL)acceptsFirstResponder{return YES;}
- (void)resetView{_arrangeGesture=NO;_arrangeBase.clear();_arrangeIDs.clear();[self cancelPianoInteraction];[self clearPianoSelection];_pitchReady=NO;[self.heights removeAllObjects];self.zoom=1;self.originBeat=0;self.selectionTrack=-1;self.selectionStart=self.selectionEnd=0;[self resizeRows];}
@synthesize track=_track;
- (void)setTrack:(NSInteger)track{if(_track!=track){[self cancelPianoInteraction];[self clearPianoSelection];_pitchReady=NO;}_track=track;}
- (BOOL)isPiano{return self.midi&&self.track>=0&&self.track<(NSInteger)self.midi->tracks.size()&&!self.overview&&!self.clips[@(self.track)];}
- (void)initialPitchRange{
    if(_pitchReady||![self isPiano])return;_pitchReady=YES;auto notes=self.midi->tracks[self.track].notes();
    _pianoLo=48;_pianoHi=84;if(!notes.empty()){int lo=127,hi=0;for(auto&n:notes){lo=std::min(lo,n.pitch);hi=std::max(hi,n.pitch);}
        int span=std::clamp(hi-lo+9,24,128);_pianoLo=std::clamp((lo+hi-span+1)/2,0,128-span);_pianoHi=_pianoLo+span-1;}
}
- (CGFloat)velocityTop{return std::max<CGFloat>(85,NSHeight(self.bounds)-std::clamp<CGFloat>(NSHeight(self.bounds)*.25,74,128));}
- (CGFloat)velocityY:(int)v{CGFloat bottom=NSHeight(self.bounds)-8,top=[self velocityTop]+20;return bottom-std::clamp(v,1,127)/127.*MAX(1,bottom-top);}
- (int)velocityAtY:(CGFloat)y{CGFloat bottom=NSHeight(self.bounds)-8,top=[self velocityTop]+20;return std::clamp((int)llround(127*(bottom-y)/MAX(1,bottom-top)),1,127);}
- (CGFloat)pianoSY{[self initialPitchRange];return std::max<CGFloat>(.4,([self velocityTop]-32)/std::max(1,_pianoHi-_pianoLo+1));}
- (int)pianoPitchAt:(CGFloat)y{[self initialPitchRange];return std::clamp(_pianoHi-(int)floor((y-32)/[self pianoSY]),_pianoLo,_pianoHi);}
- (void)shiftPianoBy:(int)n{[self initialPitchRange];int span=_pianoHi-_pianoLo+1;_pianoLo=std::clamp(_pianoLo+n,0,128-span);_pianoHi=_pianoLo+span-1;[self setNeedsDisplay:YES];}
- (void)zoomPianoPitch:(int)n{[self initialPitchRange];int mid=(_pianoLo+_pianoHi)/2;int span=std::clamp(_pianoHi-_pianoLo+1+n,12,128);_pianoLo=std::clamp(mid-span/2,0,128-span);_pianoHi=_pianoLo+span-1;[self setNeedsDisplay:YES];}
- (NSRect)pianoRect:(const Note&)n{
    CGFloat x=[self xBeat:(double)n.start/self.midi->ppq],z=[self xBeat:(double)n.end/self.midi->ppq],sy=[self pianoSY];
    return NSMakeRect(x,32+(_pianoHi-n.pitch)*sy+std::min<CGFloat>(1,sy*.15),std::max<CGFloat>(2,z-x-1),std::max<CGFloat>(1,sy-std::min<CGFloat>(2,sy*.3)));
}
- (NSInteger)pianoHit:(NSPoint)p{
    if(![self isPiano]||p.x<[self left]||p.y<32||p.y>=[self velocityTop])return -1;auto notes=self.midi->tracks[self.track].notes();int pitch=[self pianoPitchAt:p.y];
    for(NSInteger j=(NSInteger)notes.size()-1;j>=0;j--){auto&n=notes[j];if(n.pitch!=pitch)continue;NSRect r=[self pianoRect:n];if(p.x>=NSMinX(r)-1&&p.x<=NSMaxX(r)+1)return j;}return -1;
}
- (std::vector<size_t>)selectedPianoIndices{
    if(_noteTrack!=self.track||![self isPiano])return {};return ciapo::edit::findNotes(self.midi->tracks[self.track].notes(),_selectedNotes);
}
- (BOOL)hasSelectedPianoNote{return !([self selectedPianoIndices]).empty();}
- (void)clearPianoSelection{_selectedNotes.clear();_noteTrack=-1;[self setNeedsDisplay:YES];}
- (void)selectPianoNotes:(const std::vector<Note>&)notes{_selectedNotes=notes;_noteTrack=self.track;[self clearRange];[self setNeedsDisplay:YES];}
- (void)selectPianoNote:(const Note&)n{[self selectPianoNotes:std::vector<Note>{n}];}
- (void)selectAllPianoNotes{if([self isPiano])[self selectPianoNotes:self.midi->tracks[self.track].notes()];}
- (BOOL)applyPianoNotes:(const std::vector<size_t>&)indices replacing:(const std::vector<Note>&)notes{
    if(![self isPiano]||!self.editPianoNotes)return NO;if(!self.editPianoNotes(self.track,indices,notes))return NO;[self selectPianoNotes:notes];return YES;
}
- (BOOL)deleteSelectedPianoNote{auto indices=[self selectedPianoIndices];return !indices.empty()&&[self applyPianoNotes:indices replacing:std::vector<Note>{}];}
- (BOOL)splitPianoNotesAt:(Tick)tick indices:(const std::vector<size_t>&)indices{
    if(![self isPiano])return NO;auto all=self.midi->tracks[self.track].notes();std::vector<size_t> changed;std::vector<Note> result;
    for(auto i:indices)if(i<all.size()&&all[i].start<tick&&tick<all[i].end){auto a=all[i],b=a;a.end=tick;b.start=tick;changed.push_back(i);result.push_back(a);result.push_back(b);}
    return !changed.empty()&&[self applyPianoNotes:changed replacing:result];
}
- (BOOL)nudgePianoBy:(int)semitones ticks:(Tick)ticks{
    auto indices=[self selectedPianoIndices];if(indices.empty())return NO;auto all=self.midi->tracks[self.track].notes();std::vector<Note> result;
    for(auto i:indices){auto n=all[i];n.start+=ticks;n.end+=ticks;n.pitch+=semitones;result.push_back(n);}return [self applyPianoNotes:indices replacing:result];
}
- (void)fitPianoSelection{
    if(![self isPiano]){[self fitTimeline];return;}auto indices=[self selectedPianoIndices];auto all=self.midi->tracks[self.track].notes();if(indices.empty()){[self fitTimeline];_pitchReady=NO;[self initialPitchRange];return;}
    Tick a=0xfffffff,b=0;int lo=127,hi=0;for(auto i:indices){auto n=all[i];a=std::min(a,n.start);b=std::max(b,n.end);lo=std::min(lo,n.pitch);hi=std::max(hi,n.pitch);}double span=std::max(1.,(double)(b-a)/self.midi->ppq*1.3);self.zoom=std::clamp([self totalBeats]/span,1.,std::max(64.,[self totalBeats]));self.originBeat=std::max(0.,(double)a/self.midi->ppq-span*.12);[self clampOrigin];int pspan=std::clamp(hi-lo+7,12,128);_pianoLo=std::clamp((lo+hi-pspan+1)/2,0,128-pspan);_pianoHi=_pianoLo+pspan-1;_pitchReady=YES;[self setNeedsDisplay:YES];
}
- (void)stopPianoAudition{
    ++_auditionGeneration;if(_auditionPitch>=0&&self.auditionNote)self.auditionNote(_auditionTrack,_auditionPitch,_auditionChannel,_auditionVelocity,NO);
    _auditionPitch=-1;_auditionTrack=-1;[self setNeedsDisplay:YES];
}
- (void)playPianoPitch:(int)p channel:(int)c velocity:(int)v{
    if(_auditionPitch==p&&_auditionChannel==c&&_auditionTrack==self.track&&_auditionVelocity==v)return;[self stopPianoAudition];_auditionPitch=p;_auditionChannel=c;_auditionVelocity=v;_auditionTrack=self.track;
    if(self.auditionNote)self.auditionNote(self.track,p,c,v,YES);[self setNeedsDisplay:YES];
}
- (void)releaseVelocityAudition{
    if(_auditionPitch<0)return;NSUInteger generation=_auditionGeneration;__weak Canvas*ws=self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,(int64_t)(.18*NSEC_PER_SEC)),dispatch_get_main_queue(),^{Canvas*cv=ws;if(cv&&cv->_auditionGeneration==generation)[cv stopPianoAudition];});
}
- (void)auditionVelocityNote:(const Note&)n force:(BOOL)force{
    double now=NSProcessInfo.processInfo.systemUptime;
    if(!force&&now-_lastVelocityAudition<.12)return;
    _lastVelocityAudition=now;_lastVelocityNote=n;[self playPianoPitch:n.pitch channel:n.channel velocity:n.velocity];
}
- (void)cancelPianoInteraction{_scissorGesture=_velocityBrush=_velocityPreviewOnly=NO;_strokeNotes.clear();_velocityEdits.clear();_scissorCuts.clear();_pianoGesture=_pianoAdding=_pianoResizing=_pianoKeyHeld=_pianoMarquee=_velocityGesture=_collapseOnClick=NO;_pianoDrafts.clear();[self stopPianoAudition];}
- (BOOL)resignFirstResponder{[self cancelPianoInteraction];return [super resignFirstResponder];}
- (void)preparePianoGesture:(const std::vector<Note>&)all indices:(const std::vector<size_t>&)indices{
    _pianoIndices=indices;_pianoSources.clear();for(auto i:indices)_pianoSources.push_back(all[i]);_pianoDrafts=_pianoSources;_pianoChanged=NO;_pianoGesture=YES;
}
- (void)updateVelocityDraft:(int)value{
    int delta=value-_velocityAnchor;_pianoDrafts=_pianoSources;_pianoChanged=NO;for(auto&n:_pianoDrafts){int old=n.velocity;n.velocity=std::clamp(n.velocity+delta,1,127);if(n.velocity!=old)_pianoChanged=YES;}[self setNeedsDisplay:YES];
}
- (NSInteger)velocityHit:(NSPoint)p notes:(const std::vector<Note>&)notes{
    auto chosen=[self selectedPianoIndices];std::set<size_t> sel(chosen.begin(),chosen.end());NSInteger best=-1;double cost=1e20;
    for(size_t j=0;j<notes.size();j++){auto&n=notes[j];double x=[self xBeat:(double)n.start/self.midi->ppq],y=[self velocityY:n.velocity];if(x<[self left]||x>NSWidth(self.bounds))continue;double dist=hypot(x-p.x,y-p.y);if(dist>8)continue;double c=dist-(sel.count(j)?.15:0);if(c<cost){best=j;cost=c;}}return best;
}
- (void)paintVelocityFrom:(NSPoint)a to:(NSPoint)b{
    CGFloat l=[self left],w=NSWidth(self.bounds);a.x=std::clamp<CGFloat>(a.x,l,w);b.x=std::clamp<CGFloat>(b.x,l,w);
    double minX=std::min(a.x,b.x)-3,maxX=std::max(a.x,b.x)+3;NSInteger audition=-1;double closest=1e30;
    for(size_t j=0;j<_strokeNotes.size();j++){auto&n=_strokeNotes[j];double x=[self xBeat:(double)n.start/self.midi->ppq];if(x>maxX)break;if(x<minX||x<l||x>w)continue;double y;if(!ciapo::edit::strokeYAtX(x,a.x,a.y,b.x,b.y,3,y))continue;
        int value=[self velocityAtY:y];_velocityEdits[j]=value;double distance=fabs(x-b.x);if(distance<closest){closest=distance;audition=j;}
    }
    _pianoIndices.clear();_pianoSources.clear();_pianoDrafts.clear();_pianoChanged=NO;
    for(auto&entry:_velocityEdits){auto n=_strokeNotes[entry.first];_pianoIndices.push_back(entry.first);_pianoSources.push_back(n);_pianoChanged|=n.velocity!=entry.second;n.velocity=entry.second;_pianoDrafts.push_back(n);}
    if(audition>=0){auto n=_strokeNotes[audition];n.velocity=_velocityEdits[audition];_lastVelocityNote=n;[self auditionVelocityNote:n force:_auditionPitch<0];}
    [self setNeedsDisplay:YES];
}
- (void)cutStrokeFrom:(NSPoint)a to:(NSPoint)b modifiers:(NSEventModifierFlags)mod{
    CGFloat l=[self left],w=NSWidth(self.bounds),top=32,bottom=[self velocityTop];double maxX=std::max(a.x,b.x),minX=std::min(a.x,b.x);double grid=(mod&NSEventModifierFlagOption)?0:self.pianoGrid;
    for(size_t j=0;j<_strokeNotes.size();j++){
        auto&n=_strokeNotes[j];if(_scissorCuts.count(j)||n.pitch<_pianoLo||n.pitch>_pianoHi)continue;NSRect r=[self pianoRect:n];
        if(NSMinX(r)>maxX)break;if(NSMaxX(r)<minX)continue;double x=0;
        if(!ciapo::edit::strokeRectX(a.x,a.y,b.x,b.y,std::max<double>(l,NSMinX(r)),std::max<double>(top,NSMinY(r)),std::min<double>(w,NSMaxX(r)),std::min<double>(bottom,NSMaxY(r)),x))continue;
        Tick cut=ciapo::edit::strokeCutTick(n,self.midi->ppq,[self beatAt:x snap:NO],grid);if(cut>n.start&&cut<n.end)_scissorCuts[j]=cut;
    }
    [self setNeedsDisplay:YES];
}
- (BOOL)pianoMouseDownAt:(NSPoint)p clicks:(NSInteger)clicks modifiers:(NSEventModifierFlags)mod{
    if(![self isPiano]||p.y<32)return NO;[self stopPianoAudition];[self initialPitchRange];auto notes=self.midi->tracks[self.track].notes();auto indices=[self selectedPianoIndices];BOOL toggle=(mod&NSEventModifierFlagCommand)!=0,add=(mod&NSEventModifierFlagShift)!=0;_pianoDown=p;_pianoOriginDown=self.originBeat;_pianoAdding=_pianoResizing=_resizeStart=_pianoChanged=_collapseOnClick=NO;
    if(p.y>=[self velocityTop]){
        if(p.x<[self left]||p.y<[self velocityTop]+19)return YES;NSInteger hit=[self velocityHit:p notes:notes];
        if(toggle||add){if(hit<0)return YES;auto it=std::find(indices.begin(),indices.end(),(size_t)hit);if(it==indices.end())indices.push_back(hit);else if(toggle)indices.erase(it);std::vector<Note> chosen;for(auto i:indices)chosen.push_back(notes[i]);[self selectPianoNotes:chosen];_velocityPreviewOnly=YES;[self auditionVelocityNote:notes[hit] force:YES];return YES;}
        _strokeNotes=notes;_strokeLast=p;_velocityHitIndex=hit;_velocityEdits.clear();_velocityGesture=YES;_velocityBrush=hit<0;
        if(hit>=0){
            if(std::find(indices.begin(),indices.end(),(size_t)hit)==indices.end()){[self selectPianoNote:notes[hit]];indices={(size_t)hit};}
            _velocityAnchor=notes[hit].velocity;[self preparePianoGesture:notes indices:indices];[self auditionVelocityNote:notes[hit] force:YES];
        }else{[self preparePianoGesture:notes indices:std::vector<size_t>{}];[self paintVelocityFrom:p to:p];}
        return YES;
    }
    int pitch=[self pianoPitchAt:p.y];if(p.x<[self left]){_pianoKeyHeld=YES;int ch=ciapo::edit::noteChannel(self.midi->tracks[self.track]);[self playPianoPitch:pitch channel:ch velocity:90];return YES;}
    if(self.scissors){_scissorGesture=YES;_strokeNotes=notes;_scissorCuts.clear();_strokeLast=p;[self cutStrokeFrom:p to:p modifiers:mod];return YES;}
    NSInteger hit=[self pianoHit:p];_noteIndex=hit;
    if(hit>=0){
        auto it=std::find(indices.begin(),indices.end(),(size_t)hit);if(toggle||add){if(it==indices.end())indices.push_back(hit);else if(toggle)indices.erase(it);std::vector<Note> chosen;for(auto i:indices)chosen.push_back(notes[i]);[self selectPianoNotes:chosen];return YES;}
        if(it==indices.end()){[self selectPianoNote:notes[hit]];indices={(size_t)hit};}else _collapseOnClick=indices.size()>1;
        _sourceNote=notes[hit];_draft=_sourceNote;[self preparePianoGesture:notes indices:indices];NSRect r=[self pianoRect:_sourceNote];CGFloat edge=std::min<CGFloat>(6,NSWidth(r)*.23);
        _pianoResizing=NSWidth(r)>=12&&(p.x>=NSMaxX(r)-edge||p.x<=NSMinX(r)+edge);_resizeStart=_pianoResizing&&p.x<=NSMinX(r)+edge;
        [self playPianoPitch:_sourceNote.pitch channel:_sourceNote.channel velocity:_sourceNote.velocity];return YES;
    }
    if(!self.pencil&&clicks<2){_pianoMarquee=YES;_marqueeEnd=p;_marqueeBase.clear();if(add||toggle){for(auto i:indices)_marqueeBase.push_back(notes[i]);}else [self clearPianoSelection];[self clearRange];return YES;}
    if(!self.editPianoNotes)return YES;[self clearPianoSelection];double grid=(mod&NSEventModifierFlagOption)?0:self.pianoGrid;Tick start=std::min<Tick>(0xffffffe,ciapo::edit::pianoTick(self.midi->ppq,[self beatAt:p.x snap:NO],grid,YES));Tick len=std::max<Tick>(1,llround((self.pianoGrid>0?self.pianoGrid:.25)*self.midi->ppq));
    _draft={SIZE_MAX,SIZE_MAX,start,std::min<Tick>(0xfffffff,start+len),pitch,90,ciapo::edit::noteChannel(self.midi->tracks[self.track])};_sourceNote=_draft;_pianoIndices.clear();_pianoSources={_draft};_pianoDrafts={_draft};_pianoAdding=_pianoGesture=YES;[self clearRange];[self playPianoPitch:pitch channel:_draft.channel velocity:_draft.velocity];[self setNeedsDisplay:YES];return YES;
}
- (NSRect)pianoMarqueeRect{return NSMakeRect(std::min(_pianoDown.x,_marqueeEnd.x),std::min(_pianoDown.y,_marqueeEnd.y),fabs(_pianoDown.x-_marqueeEnd.x),fabs(_pianoDown.y-_marqueeEnd.y));}
- (BOOL)pianoMouseDraggedAt:(NSPoint)p modifiers:(NSEventModifierFlags)mod{
    if(_pianoKeyHeld){if([self isPiano]&&p.x<[self left]&&p.y>=32&&p.y<[self velocityTop])[self playPianoPitch:[self pianoPitchAt:p.y] channel:_auditionChannel velocity:_auditionVelocity];else [self stopPianoAudition];return YES;}
    if(_pianoMarquee){_marqueeEnd=NSMakePoint(std::clamp<CGFloat>(p.x,[self left],NSWidth(self.bounds)),std::clamp<CGFloat>(p.y,32,[self velocityTop]));auto notes=self.midi->tracks[self.track].notes();auto base=ciapo::edit::findNotes(notes,_marqueeBase);std::set<size_t> chosen(base.begin(),base.end());NSRect area=[self pianoMarqueeRect];for(size_t i=0;i<notes.size();i++)if(notes[i].pitch>=_pianoLo&&notes[i].pitch<=_pianoHi&&NSIntersectsRect(area,[self pianoRect:notes[i]]))chosen.insert(i);std::vector<Note> selected;for(auto i:chosen)selected.push_back(notes[i]);[self selectPianoNotes:selected];return YES;}
    if(_scissorGesture){[self cutStrokeFrom:_strokeLast to:p modifiers:mod];_strokeLast=p;return YES;}
    if(_velocityPreviewOnly)return YES;
    if(!_pianoGesture||![self isPiano])return NO;
    if(_velocityGesture){
        // A vertical movement edits the clicked note/selection. A horizontal or
        // diagonal stroke samples all crossed note-on times, including chords.
        if(!_velocityBrush&&fabs(p.x-_pianoDown.x)>6){_velocityBrush=YES;_velocityEdits.clear();_strokeLast=_pianoDown;}
        if(_velocityBrush){[self paintVelocityFrom:_strokeLast to:p];_strokeLast=p;return YES;}
        if(_velocityHitIndex>=0&&fabs(p.y-_pianoDown.y)>1){int value=std::clamp(_velocityAnchor+[self velocityAtY:p.y]-[self velocityAtY:_pianoDown.y],1,127);[self updateVelocityDraft:value];auto n=_strokeNotes[_velocityHitIndex];n.velocity=value;_lastVelocityNote=n;[self auditionVelocityNote:n force:NO];}
        return YES;
    }
    double grid=(mod&NSEventModifierFlagOption)?0:self.pianoGrid;if(fabs(p.x-_pianoDown.x)>2||fabs(p.y-_pianoDown.y)>2)_pianoChanged=YES;if(!_pianoChanged)return YES;
    if(p.x>NSWidth(self.bounds)-9&&self.zoom>1){self.originBeat+=std::max(.03,8/[self scale]);[self clampOrigin];}else if(p.x<[self left]+3&&self.zoom>1){self.originBeat-=std::max(.03,8/[self scale]);[self clampOrigin];}
    if(!_pianoAdding&&!_pianoResizing){if(p.y<36)[self shiftPianoBy:1];else if(p.y>[self velocityTop]-5)[self shiftPianoBy:-1];}
    _pianoDrafts=_pianoSources;double dx=(p.x-_pianoDown.x)/[self scale]+self.originBeat-_pianoOriginDown;
    if(_pianoAdding){Tick end=ciapo::edit::pianoTick(self.midi->ppq,[self beatAt:p.x snap:NO],grid);_pianoDrafts[0].end=std::clamp<Tick>(end,_sourceNote.start+1,0xfffffff);}
    else if(_pianoResizing){Tick anchor=_resizeStart?_sourceNote.start:_sourceNote.end;Tick delta=ciapo::edit::pianoTick(self.midi->ppq,(double)anchor/self.midi->ppq+dx,grid)-anchor;Tick low=-0xfffffff,high=0xfffffff;
        for(auto&n:_pianoSources){if(_resizeStart){low=std::max(low,-n.start);high=std::min(high,n.end-n.start-1);}else{low=std::max(low,n.start+1-n.end);high=std::min(high,(Tick)0xfffffff-n.end);}}delta=std::clamp(delta,low,high);
        for(auto&n:_pianoDrafts)if(_resizeStart)n.start+=delta;else n.end+=delta;
    }else{
        Tick delta=0;if(fabs(p.x-_pianoDown.x)>2||fabs(self.originBeat-_pianoOriginDown)>1e-6)delta=ciapo::edit::pianoTick(self.midi->ppq,(double)_sourceNote.start/self.midi->ppq+dx,grid)-_sourceNote.start;
        int dp=[self pianoPitchAt:p.y]-_sourceNote.pitch,loP=-127,hiP=127;Tick lo=-0xfffffff,hi=0xfffffff;for(auto&n:_pianoSources){lo=std::max(lo,-n.start);hi=std::min(hi,(Tick)0xfffffff-n.end);loP=std::max(loP,-n.pitch);hiP=std::min(hiP,127-n.pitch);}delta=std::clamp(delta,lo,hi);dp=std::clamp(dp,loP,hiP);
        for(auto&n:_pianoDrafts){n.start+=delta;n.end+=delta;n.pitch+=dp;}[self playPianoPitch:_sourceNote.pitch+dp channel:_sourceNote.channel velocity:_sourceNote.velocity];
    }
    [self setNeedsDisplay:YES];return YES;
}
- (BOOL)pianoMouseUp{
    if(_scissorGesture){
        _scissorGesture=NO;std::vector<size_t> indices;std::vector<Note> fragments;for(auto&cut:_scissorCuts){auto a=_strokeNotes[cut.first],b=a;a.end=cut.second;b.start=cut.second;indices.push_back(cut.first);fragments.push_back(a);fragments.push_back(b);}
        _scissorCuts.clear();_strokeNotes.clear();if(!indices.empty())[self applyPianoNotes:indices replacing:fragments];[self setNeedsDisplay:YES];return YES;
    }
    if(_velocityPreviewOnly){_velocityPreviewOnly=NO;[self releaseVelocityAudition];return YES;}
    if(_velocityGesture){
        auto indices=_pianoIndices;auto drafts=_pianoDrafts;BOOL changed=_pianoChanged;Note preview=_lastVelocityNote;BOOL audible=_auditionPitch>=0;
        _pianoGesture=_velocityGesture=_velocityBrush=NO;_pianoDrafts.clear();_strokeNotes.clear();_velocityEdits.clear();
        if(changed&&!indices.empty()){[self stopPianoAudition];if([self applyPianoNotes:indices replacing:drafts]&&audible){[self auditionVelocityNote:preview force:YES];[self releaseVelocityAudition];}}
        else [self releaseVelocityAudition];[self setNeedsDisplay:YES];return YES;
    }
    if(_pianoKeyHeld){_pianoKeyHeld=NO;[self stopPianoAudition];return YES;}if(_pianoMarquee){_pianoMarquee=NO;[self setNeedsDisplay:YES];return YES;}if(!_pianoGesture)return NO;
    BOOL adding=_pianoAdding,changed=_pianoChanged,collapse=_collapseOnClick;auto indices=_pianoIndices;auto drafts=_pianoDrafts;auto sources=_pianoSources;_pianoGesture=_pianoAdding=_pianoResizing=_velocityGesture=_collapseOnClick=NO;_pianoDrafts.clear();[self stopPianoAudition];
    bool different=drafts.size()!=sources.size();for(size_t i=0;!different&&i<drafts.size();i++)different=!ciapo::edit::sameNote(drafts[i],sources[i]);
    if(adding||(changed&&different))[self applyPianoNotes:indices replacing:drafts];else if(collapse)[self selectPianoNote:_sourceNote];[self setNeedsDisplay:YES];return YES;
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
- (void)zoomBy:(double)factor anchor:(double)anchor{double oldSpan=[self span],fraction=std::clamp((anchor-self.originBeat)/oldSpan,0.,1.);self.zoom=std::clamp(self.zoom*factor,1.,[self isPiano]?std::max(64.,[self totalBeats]):64.);self.originBeat=anchor-fraction*[self span];[self clampOrigin];[self setNeedsDisplay:YES];}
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
        auto rows=[self rows];CGFloat y=top;for(size_t j=0;j<rows.size();j++){size_t i=rows[j];CGFloat rh=[self rowHeight:i count:rows.size()];NSColor*c=trackColor(j);BOOL chosen=self.arrangementSelection?self.arrangementSelection->count(i)>0:i==(size_t)self.track;[(chosen?rgb(58,62,64):rgb(34,38,43))setFill];NSRectFill(NSMakeRect(0,y,w,rh-1));[(chosen?rgb(58,62,64):rgb(39,43,48))setFill];NSRectFill(NSMakeRect(0,y,l-1,rh-1));[c setFill];NSRectFill(NSMakeRect(4,y+7,3,rh-14));
            [[NSString stringWithFormat:@"%@ %@",self.trackIcons[@(i)]?: (self.clips[@(i)]?@"〰":@"♪"),trackName(m,i)] drawInRect:NSMakeRect(12,y+9,l-18,18)withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:11 weight:NSFontWeightSemibold],NSForegroundColorAttributeName:ink()}];NSString*type=self.clips[@(i)]?(self.clips[@(i)].file.processingFormat.channelCount==1?@"AUDIO · MONO":@"AUDIO · STEREO"):@"MIDI";[type drawAtPoint:NSMakePoint(12,y+29) withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:9 weight:NSFontWeightMedium],NSForegroundColorAttributeName:dim()}];
            AudioClip*clip=self.clips[@(i)];if(clip)[self paintWave:clip clock:clock y:y h:rh];else{
                auto notes=m.tracks[i].notes();auto cuts=ciapo::region::boundaries(m.tracks[i]);int low=127,high=0;for(auto&n:notes){low=std::min(low,n.pitch);high=std::max(high,n.pitch);}if(high-low<12){low=std::max(0,low-6);high=std::min(127,high+6);}double range=std::max(12,high-low);
                [NSGraphicsContext saveGraphicsState];NSRectClip(NSMakeRect(l,y,w-l,rh));for(size_t k=1;k<cuts.size();k++){CGFloat a=[self xBeat:(double)cuts[k-1]/m.ppq],b=[self xBeat:(double)cuts[k]/m.ppq];if(b<=a)continue;NSRect q=NSMakeRect(a+1,y+3,std::max<CGFloat>(1,b-a-2),rh-6);[[c colorWithAlphaComponent:.16]setFill];NSRectFillUsingOperation(q,NSCompositingOperationSourceOver);[[c colorWithAlphaComponent:.55]setStroke];[[NSBezierPath bezierPathWithRoundedRect:q xRadius:4 yRadius:4]stroke];if(b-a>85&&rh>60&&a>=l)[trackName(m,i) drawInRect:NSMakeRect(a+7,y+7,b-a-14,15)withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:10 weight:NSFontWeightMedium],NSForegroundColorAttributeName:c}];}
                for(auto&n:notes){CGFloat x=[self xBeat:(double)n.start/m.ppq],xx=[self xBeat:(double)n.end/m.ppq],ny=y+20+(high-n.pitch)/range*std::max<CGFloat>(5,rh-28);if(xx<l||x>w)continue;[[c colorWithAlphaComponent:.56+.4*n.velocity/127.]setFill];NSRectFillUsingOperation(NSMakeRect(x,ny,std::max<CGFloat>(1.4,xx-x),std::clamp<CGFloat>(rh/48,1.5,4)),NSCompositingOperationSourceOver);}
                [NSGraphicsContext restoreGraphicsState];
            }[self drawSelectionFor:i y:y h:rh-1];if(chosen){[[rgb(151,168,158)colorWithAlphaComponent:.50]setStroke];[[NSBezierPath bezierPathWithRect:NSInsetRect(NSMakeRect(1,y,w-2,rh-1),.5,.5)]stroke];}[rgb(68,75,84)setFill];NSRectFill(NSMakeRect(l/2-9,y+rh-4,18,2));y+=rh;}
        if(_arrangeGesture&&_arrangeMoved&&_arrangeIDs.size()>1){NSRect r=NSMakeRect(std::min(_arrangeDown.x,_arrangeEnd.x),std::min(_arrangeDown.y,_arrangeEnd.y),std::max<CGFloat>(2,fabs(_arrangeDown.x-_arrangeEnd.x)),std::max<CGFloat>(2,fabs(_arrangeDown.y-_arrangeEnd.y)));[[rgb(164,184,172)colorWithAlphaComponent:.14]setFill];NSRectFillUsingOperation(r,NSCompositingOperationSourceOver);[rgb(164,184,172)setStroke];[[NSBezierPath bezierPathWithRect:r]stroke];}
    }else if(self.clips[@(self.track)]){[self paintWave:self.clips[@(self.track)] clock:clock y:top h:h-top-8];[self drawSelectionFor:self.track y:top h:h-top-8];}
    else{
        auto notes=m.tracks[self.track].notes();[self initialPitchRange];CGFloat sy=[self pianoSY],vtop=[self velocityTop];
        for(int k=_pianoLo;k<=_pianoHi;k++){
            CGFloat y=top+(_pianoHi-k)*sy;int pc=k%12;bool black=pc==1||pc==3||pc==6||pc==8||pc==10;
            [(black?rgb(27,32,39):rgb(36,42,49))setFill];NSRectFill(NSMakeRect(l,y,w-l,sy-.5));
            [(_auditionPitch==k?accent():black?rgb(48,53,60):rgb(181,188,193))setFill];NSRectFill(NSMakeRect(0,y,l-2,sy-.5));
            if(pc==0&&sy>=8)[[NSString stringWithFormat:@"C%d",k/12-1]drawAtPoint:NSMakePoint(5,y+1)withAttributes:@{NSFontAttributeName:[NSFont monospacedDigitSystemFontOfSize:9 weight:NSFontWeightSemibold],NSForegroundColorAttributeName:rgb(24,28,34)}];
        }
        [NSGraphicsContext saveGraphicsState];NSRectClip(NSMakeRect(l,top,w-l,vtop-top));
        if(self.pianoGrid>0&&sx*self.pianoGrid>=11){double delta=self.pianoGrid;for(double b=ceil(self.originBeat/delta)*delta;b<=self.originBeat+[self span];b+=delta){[[rgb(92,105,117) colorWithAlphaComponent:.15]setFill];NSRectFillUsingOperation(NSMakeRect([self xBeat:b],top,.5,vtop-top),NSCompositingOperationSourceOver);}}
        auto selected=[self selectedPianoIndices];std::set<size_t> sel(selected.begin(),selected.end()),dragged(_pianoIndices.begin(),_pianoIndices.end());
        auto paintNote=[&](const Note&n,BOOL active){if(n.pitch<_pianoLo||n.pitch>_pianoHi)return;NSRect r=[self pianoRect:n];[((_auditionPitch==n.pitch&&_auditionChannel==n.channel&&_velocityGesture)?rgb(232,218,176):active?rgb(223,192,132):[accent() colorWithAlphaComponent:.30+.70*n.velocity/127.])setFill];[[NSBezierPath bezierPathWithRoundedRect:r xRadius:1.5 yRadius:1.5]fill];if(active){[rgb(105,90,66)setStroke];[[NSBezierPath bezierPathWithRect:NSInsetRect(r,.5,.5)]stroke];if(NSWidth(r)>19){[rgb(122,103,71)setFill];NSRectFill(NSMakeRect(NSMinX(r)+2,NSMinY(r)+1,2,std::max<CGFloat>(1,NSHeight(r)-2)));NSRectFill(NSMakeRect(NSMaxX(r)-4,NSMinY(r)+1,2,std::max<CGFloat>(1,NSHeight(r)-2)));}if(NSWidth(r)>37&&NSHeight(r)>13)[[NSString stringWithFormat:@"%d",n.velocity]drawAtPoint:NSMakePoint(NSMinX(r)+7,NSMinY(r)+1)withAttributes:@{NSFontAttributeName:[NSFont monospacedDigitSystemFontOfSize:9 weight:NSFontWeightMedium],NSForegroundColorAttributeName:rgb(55,48,35)}];}};
        for(size_t j=0;j<notes.size();j++)if(!(_pianoGesture&&dragged.count(j)))paintNote(notes[j],sel.count(j));if(_pianoGesture)for(auto&n:_pianoDrafts)paintNote(n,YES);
        if(_scissorGesture){[rgb(221,159,137)setFill];for(auto&cut:_scissorCuts){auto&n=_strokeNotes[cut.first];NSRect r=[self pianoRect:n];CGFloat x=[self xBeat:(double)cut.second/m.ppq];NSRectFill(NSMakeRect(x-1,NSMinY(r),2,NSHeight(r)));}}
        if(_pianoMarquee){NSRect r=[self pianoMarqueeRect];[[rgb(211,194,158)colorWithAlphaComponent:.13]setFill];NSRectFillUsingOperation(r,NSCompositingOperationSourceOver);[rgb(211,194,158)setStroke];[[NSBezierPath bezierPathWithRect:r]stroke];}
        [NSGraphicsContext restoreGraphicsState];
        // Velocity lane: individual note-on values, independent of track fader.
        [rgb(26,31,36)setFill];NSRectFill(NSMakeRect(0,vtop,w,h-vtop));[rgb(93,100,103)setFill];NSRectFill(NSMakeRect(0,vtop,w,1));
        [@"VEL" drawAtPoint:NSMakePoint(6,vtop+4)withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:10 weight:NSFontWeightSemibold],NSForegroundColorAttributeName:ink()}];
        for(int value:{127,64,1}){CGFloat yy=[self velocityY:value];[[NSString stringWithFormat:@"%d",value]drawAtPoint:NSMakePoint(7,yy-5)withAttributes:sm];[[rgb(100,111,118)colorWithAlphaComponent:.20]setFill];NSRectFillUsingOperation(NSMakeRect(l,yy,w-l,.5),NSCompositingOperationSourceOver);}
        [NSGraphicsContext saveGraphicsState];NSRectClip(NSMakeRect(l,vtop+19,w-l,h-vtop-19));
        auto stem=[&](const Note&n,BOOL active){CGFloat x=[self xBeat:(double)n.start/self.midi->ppq],y=[self velocityY:n.velocity],bottom=h-8;if(x<l||x>w)return;[(active?rgb(223,192,132):[accent() colorWithAlphaComponent:.55])setFill];NSRectFillUsingOperation(NSMakeRect(x-1,y,active?2.5:1.4,std::max<CGFloat>(1,bottom-y)),NSCompositingOperationSourceOver);[[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x-(active?3:2),y-(active?3:2),active?6:4,active?6:4)]fill];};
        for(size_t j=0;j<notes.size();j++)if(!sel.count(j)&&!(_pianoGesture&&dragged.count(j)))stem(notes[j],NO);for(auto j:selected)if(!(_pianoGesture&&dragged.count(j)))stem(notes[j],YES);if(_pianoGesture)for(auto&n:_pianoDrafts)stem(n,YES);[NSGraphicsContext restoreGraphicsState];
        NSString*summary=@"Velocity · clic ascolta · trascina per disegnare";std::vector<Note> selectedValues;if(_pianoGesture)selectedValues=_pianoDrafts;else for(auto j:selected)selectedValues.push_back(notes[j]);if(!selectedValues.empty()){int lo=127,hi=1;for(auto&n:selectedValues){lo=std::min(lo,n.velocity);hi=std::max(hi,n.velocity);}summary=lo==hi?[NSString stringWithFormat:@"%lu note · velocity %d",(unsigned long)selectedValues.size(),lo]:[NSString stringWithFormat:@"%lu note · velocity %d–%d",(unsigned long)selectedValues.size(),lo,hi];}
        [summary drawAtPoint:NSMakePoint(l+8,vtop+4) withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:10 weight:NSFontWeightMedium],NSForegroundColorAttributeName:ink()}];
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
- (BOOL)arrangementMouseDownAt:(NSPoint)p clicks:(NSInteger)clicks modifiers:(NSEventModifierFlags)mod{
    if(!self.overview||!self.selectTracks||self.scissors||p.y<32||clicks>1||(mod&NSEventModifierFlagOption))return NO;
    BOOL edge=NO;NSInteger hit=[self rowAt:p.y edge:&edge];if(hit<0||edge)return NO;
    _arrangeGesture=YES;_arrangeMoved=NO;_arrangeDown=_arrangeEnd=p;_arrangePrimary=hit;_arrangeToggle=(mod&(NSEventModifierFlagCommand|NSEventModifierFlagControl))!=0;_arrangeExtend=_arrangeToggle||(mod&NSEventModifierFlagShift);
    _arrangeBase=self.arrangementSelection?*self.arrangementSelection:std::set<size_t>{};_arrangeIDs=_arrangeExtend?_arrangeBase:std::set<size_t>{};
    if(_arrangeToggle&&_arrangeIDs.count(hit))_arrangeIDs.erase(hit);else _arrangeIDs.insert(hit);
    if((mod&NSEventModifierFlagShift)&&self.track>=0){auto rows=[self rows];auto a=std::find(rows.begin(),rows.end(),(size_t)self.track),z=std::find(rows.begin(),rows.end(),(size_t)hit);if(a!=rows.end()&&z!=rows.end()){if(a>z)std::swap(a,z);for(;a<=z;++a)_arrangeIDs.insert(*a);}}
    [self clearRange];self.selectTracks(_arrangeIDs,hit);return YES;
}
- (BOOL)arrangementMouseDraggedAt:(NSPoint)p{
    if(!_arrangeGesture)return NO;_arrangeEnd=p;if(!_arrangeMoved&&hypot(p.x-_arrangeDown.x,p.y-_arrangeDown.y)<3)return YES;_arrangeMoved=YES;
    auto rows=[self rows];_arrangeIDs=_arrangeExtend?_arrangeBase:std::set<size_t>{};CGFloat top=32,lo=std::min(p.y,_arrangeDown.y),hi=std::max(p.y,_arrangeDown.y);
    for(auto i:rows){CGFloat h=[self rowHeight:i count:rows.size()];if(top+h>lo&&top<=hi)_arrangeIDs.insert(i);top+=h;}
    self.selectTracks(_arrangeIDs,_arrangePrimary);
    if(_arrangeIDs.size()==1&&_arrangeDown.x>=[self left]&&p.x>=[self left]){
        self.selectionTrack=*_arrangeIDs.begin();self.selectionStart=[self beatAt:_arrangeDown.x snap:YES];self.selectionEnd=[self beatAt:p.x snap:YES];if(self.rangeChanged)self.rangeChanged();
    }else [self clearRange];[self setNeedsDisplay:YES];return YES;
}
- (BOOL)arrangementMouseUp{
    if(!_arrangeGesture)return NO;_arrangeGesture=NO;
    if(!_arrangeMoved&&!_arrangeExtend&&_arrangeDown.x>=[self left]&&self.seek)self.seek([self beatAt:_arrangeDown.x snap:YES]);
    if(_arrangeIDs.size()>1)[self clearRange];[self setNeedsDisplay:YES];return YES;
}
- (void)mouseDown:(NSEvent*)e{
    if(!self.midi)return;[self.window makeFirstResponder:self];NSPoint p=[self convertPoint:e.locationInWindow fromView:nil];
    if([self isPiano]&&p.y<32){if(p.x>=[self left]&&self.seek)self.seek([self beatAt:p.x snap:!(e.modifierFlags&NSEventModifierFlagOption)]);return;}
    if([self arrangementMouseDownAt:p clicks:e.clickCount modifiers:e.modifierFlags])return;
    if([self pianoMouseDownAt:p clicks:e.clickCount modifiers:e.modifierFlags])return;
    if([self isPiano]&&p.y>=32&&p.x>=[self left])[self clearPianoSelection];
    BOOL edge=NO;NSInteger idx=[self rowAt:p.y edge:&edge];if(idx>=0&&self.selectTrack&&!([self isPiano]&&idx==self.track))self.selectTrack(idx);
    if(self.overview&&edge&&idx>=0){_resizing=YES;_resizeTrack=idx;_initialY=p.y;_initialHeight=[self rowHeight:idx count:([self rows]).size()];return;}
    if(p.x<[self left])return;double b=[self beatAt:p.x snap:!(e.modifierFlags&NSEventModifierFlagOption)];
    if(self.scissors&&idx>=0){if(self.splitAt)self.splitAt(b);return;}if(p.y<32){[self clearRange];if(self.seek)self.seek(b);return;}if(idx<0)return;
    if(e.clickCount>=2){double a=0,z=[self totalBeats];AudioClip*c=self.clips[@(idx)];if(c){TempoClock clock(*self.midi);double sec=clock.seconds(b);BOOL found=NO;for(auto&r:c->regions)if(sec>=r.at&&sec<r.end(c.file.processingFormat.sampleRate)){a=clock.beat(std::max(0.,r.at));z=clock.beat(r.end(c.file.processingFormat.sampleRate));found=YES;break;}if(!found){[self clearRange];return;}}
        else{auto bounds=ciapo::region::boundaries(self.midi->tracks[idx]);Tick tick=llround(b*self.midi->ppq);auto next=std::upper_bound(bounds.begin(),bounds.end(),tick);if(next==bounds.end()||next==bounds.begin()){[self clearRange];return;}a=(double)*std::prev(next)/self.midi->ppq;z=(double)*next/self.midi->ppq;}
        self.selectionTrack=idx;self.selectionStart=a;self.selectionEnd=z;if(self.rangeChanged)self.rangeChanged();[self setNeedsDisplay:YES];if(self.overview&&self.openRegionEditor)self.openRegionEditor(idx,a,z);return;}
    if(self.moveAudioRegion&&self.clips[@(idx)]&&(!self.overview||(e.modifierFlags&NSEventModifierFlagOption))&&!(e.modifierFlags&NSEventModifierFlagShift)){
        AudioClip*c=self.clips[@(idx)];TempoClock clock(*self.midi);double sec=clock.seconds([self beatAt:p.x snap:NO]);
        for(auto&r:c->regions)if(sec>=r.at&&sec<r.end(c.file.processingFormat.sampleRate)){
            _movingAudio=YES;_moved=NO;_moveSource=idx;_moveTarget=idx;_moveStart=clock.beat(std::max(0.,r.at));_moveEnd=clock.beat(r.end(c.file.processingFormat.sampleRate));_moveDestination=_moveStart;_anchorBeat=b;_pointerX=p.x;
            self.selectionTrack=idx;self.selectionStart=_moveStart;self.selectionEnd=_moveEnd;if(self.rangeChanged)self.rangeChanged();[self setNeedsDisplay:YES];return;
        }
    }
    _dragging=YES;_moved=NO;_pointerX=p.x;_anchorBeat=b;self.selectionTrack=idx;self.selectionStart=b;self.selectionEnd=b;if(self.rangeChanged)self.rangeChanged();
}
- (void)mouseDragged:(NSEvent*)e{NSPoint p=[self convertPoint:e.locationInWindow fromView:nil];if([self arrangementMouseDraggedAt:p])return;if([self pianoMouseDraggedAt:p modifiers:e.modifierFlags])return;if(_movingAudio){
    if(fabs(p.x-_pointerX)>3)_moved=YES;
    _moveTarget=[self rowAt:p.y edge:NULL];double beat=[self beatAt:p.x snap:!(e.modifierFlags&NSEventModifierFlagOption)];
    _moveDestination=std::max(0.,_moveStart+beat-_anchorBeat);
    self.selectionTrack=_moveTarget>=0?_moveTarget:_moveSource;self.selectionStart=_moveDestination;self.selectionEnd=_moveDestination+_moveEnd-_moveStart;
    if(self.rangeChanged)self.rangeChanged();[self setNeedsDisplay:YES];return;
    }if(_resizing){self.heights[@(_resizeTrack)]=@(std::clamp<CGFloat>(_initialHeight+p.y-_initialY,44,340));[self resizeRows];if(self.rowHeightChanged)self.rowHeightChanged(_resizeTrack);[self.window invalidateCursorRectsForView:self];return;}if(!_dragging)return;if(fabs(p.x-_pointerX)>3)_moved=YES;self.selectionEnd=[self beatAt:p.x snap:!(e.modifierFlags&NSEventModifierFlagOption)];if(self.rangeChanged)self.rangeChanged();[self setNeedsDisplay:YES];}
- (void)mouseUp:(NSEvent*)e{(void)e;if([self arrangementMouseUp])return;if([self pianoMouseUp])return;if(_movingAudio){_movingAudio=NO;if(_moved&&self.moveAudioRegion)self.moveAudioRegion(_moveSource,_moveTarget,_moveStart,_moveEnd,_moveDestination);else{[self clearRange];if(self.seek)self.seek(_anchorBeat);}return;}if(_resizing){_resizing=NO;return;}if(!_dragging)return;_dragging=NO;if(!_moved||![self hasRange]){[self clearRange];if(self.seek)self.seek(_anchorBeat);}else if(self.rangeChanged)self.rangeChanged();}
- (NSMenu*)menuForEvent:(NSEvent*)e{NSPoint p=[self convertPoint:e.locationInWindow fromView:nil];if(self.overview&&(e.modifierFlags&NSEventModifierFlagControl)&&[self arrangementMouseDownAt:p clicks:1 modifiers:e.modifierFlags]){[self arrangementMouseUp];return nil;}if([self isPiano]&&self.pianoMenu){NSInteger hit=[self pianoHit:p];if(hit>=0){auto selected=[self selectedPianoIndices];if(std::find(selected.begin(),selected.end(),(size_t)hit)==selected.end())[self selectPianoNote:self.midi->tracks[self.track].notes()[hit]];}return self.pianoMenu();}NSInteger idx=[self rowAt:p.y edge:NULL];if(idx>=0&&self.selectTrack)self.selectTrack(idx);if(idx>=0&&self.selectionTrack!=idx)[self clearRange];return self.regionMenu?self.regionMenu(idx):nil;}
@end

