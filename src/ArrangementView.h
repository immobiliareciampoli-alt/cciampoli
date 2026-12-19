#pragma once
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
@property(nonatomic) BOOL overview,scissors;
@property(nonatomic) double beat,selectionStart,selectionEnd,zoom,originBeat;
@property(nonatomic,copy) void(^seek)(double);
@property(nonatomic,copy) void(^selectTrack)(NSInteger);
@property(nonatomic,copy) void(^rangeChanged)(void);
@property(nonatomic,copy) void(^splitAt)(double);
@property(nonatomic,copy) NSMenu*(^regionMenu)(NSInteger);
@property(nonatomic,copy) void(^dropFiles)(NSArray<NSURL*>*,double,NSInteger);
@property(nonatomic,copy) void(^openRegionEditor)(NSInteger,double,double);
@property(nonatomic,copy) void(^moveAudioRegion)(NSInteger,NSInteger,double,double,double);
- (void)resetView;
- (void)resizeRows;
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
}
- (instancetype)initWithFrame:(NSRect)f{if((self=[super initWithFrame:f])){_heights=[NSMutableDictionary dictionary];_zoom=1;_track=-1;_selectionTrack=-1;[self registerForDraggedTypes:@[NSPasteboardTypeFileURL]];}return self;}
- (BOOL)isFlipped{return YES;}
- (BOOL)acceptsFirstResponder{return YES;}
- (void)resetView{[self.heights removeAllObjects];self.zoom=1;self.originBeat=0;self.selectionTrack=-1;self.selectionStart=self.selectionEnd=0;[self resizeRows];}
- (std::vector<size_t>)rows{if(self.trackOrder)return *self.trackOrder;std::vector<size_t>a;if(self.midi)for(size_t i=0;i<self.midi->tracks.size();i++)if(self.midi->tracks[i].musical())a.push_back(i);return a;}
- (CGFloat)left{ return self.overview?124:50; }
- (CGFloat)rowHeight:(size_t)idx count:(size_t)count {NSNumber*n=self.heights[@(idx)];return n?std::clamp<CGFloat>(n.doubleValue,44,340):count==1?148:76;}
- (CGFloat)viewportHeight {return std::max<CGFloat>(80,self.enclosingScrollView?self.enclosingScrollView.contentSize.height:self.bounds.size.height);}
- (void)resizeRows{
    if(!self.enclosingScrollView)return;CGFloat h=[self viewportHeight];if(self.overview){auto rows=[self rows];CGFloat total=32;for(size_t i:rows)total+=[self rowHeight:i count:rows.size()];h=std::max(h,total+16);}CGFloat w=std::max<CGFloat>(100,self.enclosingScrollView.contentSize.width);
    if(fabs(self.frame.size.height-h)>.5||fabs(self.frame.size.width-w)>.5){[self setFrameSize:NSMakeSize(w,h)];[self.window invalidateCursorRectsForView:self];}[self setNeedsDisplay:YES];
}
- (void)resizeSelected:(CGFloat)delta{if(self.track<0)return;auto rows=[self rows];CGFloat h=[self rowHeight:self.track count:rows.size()];self.heights[@(self.track)]=@(std::clamp<CGFloat>(h+delta,44,340));[self resizeRows];}
- (double)totalBeats {return self.midi?std::max(4.,ceil(((double)self.midi->end()/self.midi->ppq+0.001)/4)*4):4;}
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
    if(fabs(e.scrollingDeltaX)>fabs(e.scrollingDeltaY)||(e.modifierFlags&NSEventModifierFlagShift)){self.originBeat+=(fabs(e.scrollingDeltaX)>.01?e.scrollingDeltaX:e.scrollingDeltaY)/[self scale];[self clampOrigin];[self setNeedsDisplay:YES];return;}[super scrollWheel:e];
}
- (void)magnifyWithEvent:(NSEvent*)e{NSPoint p=[self convertPoint:e.locationInWindow fromView:nil];[self zoomBy:std::max(.5,1+e.magnification) anchor:[self beatAt:p.x snap:NO]];}
- (BOOL)hasRange{return self.selectionTrack>=0&&fabs(self.selectionEnd-self.selectionStart)>1e-5;}
- (void)clearRange{self.selectionTrack=-1;self.selectionStart=self.selectionEnd=0;if(self.rangeChanged)self.rangeChanged();[self setNeedsDisplay:YES];}
- (NSInteger)rowAt:(CGFloat)y edge:(BOOL*)edge {if(edge)*edge=NO;if(!self.overview)return self.track;auto rows=[self rows];CGFloat top=32;for(size_t i:rows){CGFloat h=[self rowHeight:i count:rows.size()];if(y>=top&&y<=top+h){if(edge)*edge=(top+h-y<=6);return i;}top+=h;}return -1;}
- (void)resetCursorRects{[super resetCursorRects];if(!self.overview)return;auto rows=[self rows];CGFloat y=32;for(size_t i:rows){y+=[self rowHeight:i count:rows.size()];[self addCursorRect:NSMakeRect(0,y-6,self.bounds.size.width,6) cursor:NSCursor.resizeUpDownCursor];}}
- (void)paintWave:(AudioClip*)c clock:(const TempoClock&)clock y:(CGFloat)y h:(CGFloat)h {
    double rate=c.file.processingFormat.sampleRate;CGFloat l=[self left],w=self.bounds.size.width;for(auto&r:c->regions){double t0=r.at,t1=r.end(rate);if(t1<=0)continue;CGFloat x0=[self xBeat:clock.beat(std::max(0.,t0))],x1=[self xBeat:clock.beat(t1)];NSRect q=NSIntersectionRect(NSMakeRect(x0+1,y+3,std::max<CGFloat>(1,x1-x0-2),h-6),NSMakeRect(l,y,w-l,h));if(NSIsEmptyRect(q))continue;
        [rgb(39,70,88)setFill];[[NSBezierPath bezierPathWithRoundedRect:q xRadius:4 yRadius:4]fill];[rgb(68,113,139)setStroke];[[NSBezierPath bezierPathWithRoundedRect:q xRadius:4 yRadius:4]stroke];
        [NSGraphicsContext saveGraphicsState];NSRectClip(q);CGFloat center=y+h*.55;[rgb(128,197,225)setStroke];NSBezierPath*p=[NSBezierPath bezierPath];p.lineWidth=1.1;
        size_t first=std::min(c->peaks.size()-1,(size_t)((long double)r.first*c->peaks.size()/c.file.length)),last=std::min(c->peaks.size()-1,(size_t)((long double)(r.first+r.count)*c->peaks.size()/c.file.length));
        double spanFrames=(double)c.file.length/c->peaks.size();for(size_t k=first;k<=last;k++){double frame=std::clamp(k*spanFrames,(double)r.first,(double)(r.first+r.count));double at=t0+(frame-r.first)/rate;if(at<0)continue;CGFloat x=[self xBeat:clock.beat(at)];if(x<q.origin.x||x>NSMaxX(q))continue;CGFloat amp=std::max<CGFloat>(.6,c->peaks[k]*(h*.36));[p moveToPoint:NSMakePoint(x,center-amp)];[p lineToPoint:NSMakePoint(x,center+amp)];}[p stroke];
        if(q.size.width>70&&h>45)[c.name drawInRect:NSMakeRect(q.origin.x+7,y+6,q.size.width-14,16) withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:10 weight:NSFontWeightSemibold],NSForegroundColorAttributeName:rgb(200,231,245)}];[NSGraphicsContext restoreGraphicsState];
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
        auto rows=[self rows];CGFloat y=top;for(size_t j=0;j<rows.size();j++){size_t i=rows[j];CGFloat rh=[self rowHeight:i count:rows.size()];NSColor*c=trackColor(j);[(i==(size_t)self.track?rgb(39,47,54):rgb(30,35,42))setFill];NSRectFill(NSMakeRect(0,y,w,rh-1));[rgb(41,47,55)setFill];NSRectFill(NSMakeRect(0,y,l-1,rh-1));[c setFill];NSRectFill(NSMakeRect(4,y+7,3,rh-14));
            [[NSString stringWithFormat:@"%@ %@",self.trackIcons[@(i)]?: (self.clips[@(i)]?@"〰":@"♪"),trackName(m,i)] drawInRect:NSMakeRect(12,y+9,l-18,18)withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:11 weight:NSFontWeightSemibold],NSForegroundColorAttributeName:ink()}];NSString*type=self.clips[@(i)]?@"AUDIO":@"MIDI";[type drawAtPoint:NSMakePoint(12,y+29) withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:9 weight:NSFontWeightMedium],NSForegroundColorAttributeName:dim()}];
            AudioClip*clip=self.clips[@(i)];if(clip)[self paintWave:clip clock:clock y:y h:rh];else{
                auto notes=m.tracks[i].notes();auto cuts=ciapo::region::boundaries(m.tracks[i]);int low=127,high=0;for(auto&n:notes){low=std::min(low,n.pitch);high=std::max(high,n.pitch);}if(high-low<12){low=std::max(0,low-6);high=std::min(127,high+6);}double range=std::max(12,high-low);
                [NSGraphicsContext saveGraphicsState];NSRectClip(NSMakeRect(l,y,w-l,rh));for(size_t k=1;k<cuts.size();k++){CGFloat a=[self xBeat:(double)cuts[k-1]/m.ppq],b=[self xBeat:(double)cuts[k]/m.ppq];if(b<=a)continue;NSRect q=NSMakeRect(a+1,y+3,std::max<CGFloat>(1,b-a-2),rh-6);[[c colorWithAlphaComponent:.16]setFill];NSRectFillUsingOperation(q,NSCompositingOperationSourceOver);[[c colorWithAlphaComponent:.55]setStroke];[[NSBezierPath bezierPathWithRoundedRect:q xRadius:4 yRadius:4]stroke];if(b-a>85&&rh>60&&a>=l)[trackName(m,i) drawInRect:NSMakeRect(a+7,y+7,b-a-14,15)withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:10 weight:NSFontWeightMedium],NSForegroundColorAttributeName:c}];}
                for(auto&n:notes){CGFloat x=[self xBeat:(double)n.start/m.ppq],xx=[self xBeat:(double)n.end/m.ppq],ny=y+20+(high-n.pitch)/range*std::max<CGFloat>(5,rh-28);if(xx<l||x>w)continue;[[c colorWithAlphaComponent:.56+.4*n.velocity/127.]setFill];NSRectFillUsingOperation(NSMakeRect(x,ny,std::max<CGFloat>(1.4,xx-x),std::clamp<CGFloat>(rh/48,1.5,4)),NSCompositingOperationSourceOver);}
                [NSGraphicsContext restoreGraphicsState];
            }[self drawSelectionFor:i y:y h:rh-1];[rgb(68,75,84)setFill];NSRectFill(NSMakeRect(l/2-9,y+rh-4,18,2));y+=rh;}
    }else if(self.clips[@(self.track)]){[self paintWave:self.clips[@(self.track)] clock:clock y:top h:h-top-8];[self drawSelectionFor:self.track y:top h:h-top-8];}
    else{
        auto notes=m.tracks[self.track].notes();int lo=48,hi=84;if(!notes.empty()){lo=127;hi=0;for(auto&n:notes){lo=std::min(lo,n.pitch);hi=std::max(hi,n.pitch);}lo=std::max(0,lo-3);hi=std::min(127,hi+3);if(hi-lo<12){lo=std::max(0,lo-6);hi=std::min(127,hi+6);}}
        double sy=(h-top-8)/(hi-lo+1);for(int k=lo;k<=hi;k++){CGFloat y=top+(hi-k)*sy;int pc=k%12;bool black=pc==1||pc==3||pc==6||pc==8||pc==10;[(black?rgb(27,32,39):rgb(36,42,49))setFill];NSRectFill(NSMakeRect(l,y,w-l,sy-.5));[(black?rgb(48,53,60):rgb(84,91,99))setFill];NSRectFill(NSMakeRect(0,y,l-2,sy-.5));if(pc==0&&sy>=8)[[NSString stringWithFormat:@"C%d",k/12-1]drawAtPoint:NSMakePoint(5,y+1)withAttributes:sm];}
        [NSGraphicsContext saveGraphicsState];NSRectClip(NSMakeRect(l,top,w-l,h-top));for(auto&n:notes){CGFloat x=[self xBeat:(double)n.start/m.ppq],z=[self xBeat:(double)n.end/m.ppq],y=top+(hi-n.pitch)*sy+1;[[accent() colorWithAlphaComponent:.38+.62*n.velocity/127.]setFill];NSRectFillUsingOperation(NSMakeRect(x,y,std::max<CGFloat>(2,z-x-1),std::max<CGFloat>(1,sy-2)),NSCompositingOperationSourceOver);}[NSGraphicsContext restoreGraphicsState];[self drawSelectionFor:self.track y:top h:h-top];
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
    if(!self.midi)return;[self.window makeFirstResponder:self];NSPoint p=[self convertPoint:e.locationInWindow fromView:nil];BOOL edge=NO;NSInteger idx=[self rowAt:p.y edge:&edge];if(idx>=0&&self.selectTrack)self.selectTrack(idx);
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
- (void)mouseDragged:(NSEvent*)e{NSPoint p=[self convertPoint:e.locationInWindow fromView:nil];if(_movingAudio){
    if(fabs(p.x-_pointerX)>3)_moved=YES;
    _moveTarget=[self rowAt:p.y edge:NULL];double beat=[self beatAt:p.x snap:!(e.modifierFlags&NSEventModifierFlagOption)];
    _moveDestination=std::max(0.,_moveStart+beat-_anchorBeat);
    self.selectionTrack=_moveTarget>=0?_moveTarget:_moveSource;self.selectionStart=_moveDestination;self.selectionEnd=_moveDestination+_moveEnd-_moveStart;
    if(self.rangeChanged)self.rangeChanged();[self setNeedsDisplay:YES];return;
    }if(_resizing){self.heights[@(_resizeTrack)]=@(std::clamp<CGFloat>(_initialHeight+p.y-_initialY,44,340));[self resizeRows];[self.window invalidateCursorRectsForView:self];return;}if(!_dragging)return;if(fabs(p.x-_pointerX)>3)_moved=YES;self.selectionEnd=[self beatAt:p.x snap:!(e.modifierFlags&NSEventModifierFlagOption)];if(self.rangeChanged)self.rangeChanged();[self setNeedsDisplay:YES];}
- (void)mouseUp:(NSEvent*)e{(void)e;if(_movingAudio){_movingAudio=NO;if(_moved&&self.moveAudioRegion)self.moveAudioRegion(_moveSource,_moveTarget,_moveStart,_moveEnd,_moveDestination);else{[self clearRange];if(self.seek)self.seek(_anchorBeat);}return;}if(_resizing){_resizing=NO;return;}if(!_dragging)return;_dragging=NO;if(!_moved||![self hasRange]){[self clearRange];if(self.seek)self.seek(_anchorBeat);}else if(self.rangeChanged)self.rangeChanged();}
- (NSMenu*)menuForEvent:(NSEvent*)e{NSPoint p=[self convertPoint:e.locationInWindow fromView:nil];NSInteger idx=[self rowAt:p.y edge:NULL];if(idx>=0&&self.selectTrack)self.selectTrack(idx);if(idx>=0&&self.selectionTrack!=idx)[self clearRange];return self.regionMenu?self.regionMenu(idx):nil;}
@end
