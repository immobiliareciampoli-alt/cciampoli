#pragma once
#import <PDFKit/PDFKit.h>
#include "Score.hpp"
#include "Engraving.hpp"
using namespace ciapo::score;
static void scoreLine(CGFloat x,CGFloat y,CGFloat x2,CGFloat y2,CGFloat width=.85){NSBezierPath*p=[NSBezierPath bezierPath];p.lineWidth=width;[p moveToPoint:NSMakePoint(x,y)];[p lineToPoint:NSMakePoint(x2,y2)];[p stroke];}
static void scoreText(NSString*s,CGFloat x,CGFloat y,CGFloat size,NSColor*c=[NSColor blackColor],BOOL bold=NO){[s drawAtPoint:NSMakePoint(x,y) withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:size weight:bold?NSFontWeightSemibold:NSFontWeightRegular],NSForegroundColorAttributeName:c}];}
static NSString *italianChord(NSString*s){NSArray *letters=@[@"C",@"D",@"E",@"F",@"G",@"A",@"B"],*it=@[@"Do",@"Re",@"Mi",@"Fa",@"Sol",@"La",@"Si"];NSMutableArray *parts=[NSMutableArray array];for(NSString *part in [s componentsSeparatedByString:@"/"]){NSString*value=part;for(NSUInteger i=0;i<letters.count;i++)if([part hasPrefix:letters[i]]){value=[it[i] stringByAppendingString:[part substringFromIndex:1]];break;}[parts addObject:value];}return [parts componentsJoinedByString:@"/"];}
static NSString *displayChord(const ChartBar&bar){NSMutableArray*a=[NSMutableArray array];for(auto&p:bar.chords)[a addObject:italianChord(ns(p.second))];return [a componentsJoinedByString:@"   ·   "];}
static const CGFloat PAGE_W=842,PAGE_H=595;
@interface NotationView:NSView
@property(nonatomic,assign) Part*part;
@property(nonatomic,assign) std::vector<ChartBar>*chart;
@property(nonatomic,strong) NSMutableDictionary<NSNumber*,NSString*>*chordEdits,*lyrics;
@property(nonatomic,copy) NSString*songTitle;
@property(nonatomic) BOOL lead,printMode;
@property(nonatomic) NSInteger page;
@property(nonatomic) double beat;
@property(nonatomic,copy) void(^seek)(double);
@property(nonatomic,copy) void(^editBar)(NSInteger);
@property(nonatomic,copy) void(^editNote)(Unit,int,BOOL);
@property(nonatomic,assign) NSInteger selectedPitch;
@property(nonatomic,assign) Unit selectedAt;
- (NSInteger)pageCount;
- (NSInteger)barsPerPage;
- (NSInteger)pageForBeat:(double)beat;
- (NSData*)pdfData;
@end
@implementation NotationView
- (BOOL)isFlipped{return YES;}
- (NSInteger)barsPerSystem{return self.part?ciapo::engrave::barsPerSystem(*self.part):2;}
- (NSInteger)systemsPerPage{return self.part?ciapo::engrave::systemsPerPage(*self.part):2;}
- (NSInteger)barsPerPage{return self.lead?12:[self barsPerSystem]*[self systemsPerPage];}
- (NSInteger)barCount{return self.lead?(self.chart?(NSInteger)self.chart->size():0):(self.part?(NSInteger)self.part->measures.size():0);}
- (NSInteger)pageCount{return std::max<NSInteger>(1,([self barCount]+[self barsPerPage]-1)/[self barsPerPage]);}
- (NSInteger)pageForBeat:(double)b{Unit u=llround(b*DIV);NSInteger n=[self barCount];for(NSInteger i=0;i<n;i++){auto m=self.lead?(*self.chart)[i].measure:self.part->measures[i];if(u<m.start+m.len)return i/[self barsPerPage];}return std::max<NSInteger>(0,[self pageCount]-1);}
- (NSRect)paperInView{CGFloat z=std::min(self.bounds.size.width/PAGE_W,self.bounds.size.height/PAGE_H);return NSMakeRect((self.bounds.size.width-PAGE_W*z)/2,(self.bounds.size.height-PAGE_H*z)/2,PAGE_W*z,PAGE_H*z);}
- (void)drawRect:(NSRect)dirty{(void)dirty;[rgb(24,28,34)setFill];NSRectFill(self.bounds);NSRect page=[self paperInView];[NSGraphicsContext saveGraphicsState];NSAffineTransform*t=[NSAffineTransform transform];[t translateXBy:page.origin.x yBy:page.origin.y];[t scaleBy:page.size.width/PAGE_W];[t concat];[(self.printMode?[NSColor whiteColor]:rgb(252,251,247)) setFill];NSRectFill(NSMakeRect(0,0,PAGE_W,PAGE_H));if(![self barCount]){scoreText(@"Apri un MIDI per generare la partitura",35,50,20,dim(),YES);[NSGraphicsContext restoreGraphicsState];return;}
    NSString*title=self.songTitle.length?self.songTitle:@"Partitura MIDI";if(title.length>72)title=[[title substringToIndex:71]stringByAppendingString:@"…"];
    NSFont*titleFont=[NSFont fontWithName:@"Georgia" size:25]?:[NSFont systemFontOfSize:25 weight:NSFontWeightSemibold];[title drawInRect:NSMakeRect(35,21,PAGE_W-150,36)withAttributes:@{NSFontAttributeName:titleFont,NSForegroundColorAttributeName:rgb(24,30,31)}];
    NSString*sub=self.lead?@"Accordi e testo":ns(self.part->name);if(![title isEqual:sub])scoreText(sub,36,55,12,rgb(75,88,87),NO);else if(!self.lead)scoreText(self.part->staves==2?@"Pianoforte · doppio pentagramma":@"Partitura",36,55,11,rgb(75,88,87));
    if(!self.lead&&self.part&&self.part->measures.size()){auto&m=self.part->measures[0];scoreText([NSString stringWithFormat:@"♩ = %.0f",60000000./m.tempo],PAGE_W-134,57,12,rgb(75,88,87),YES);}
    [rgb(193,204,199)setStroke];scoreLine(35,77,PAGE_W-35,77,.65);
    if(self.lead)[self drawLead];else [self drawScore];
    scoreText(@"Ciapò Studio",36,PAGE_H-25,9,rgb(101,111,113));NSString*pg=[NSString stringWithFormat:@"%ld / %ld",(long)self.page+1,(long)[self pageCount]];scoreText(pg,PAGE_W-69,PAGE_H-26,10,rgb(75,88,87));[NSGraphicsContext restoreGraphicsState];}
- (void)drawLead{NSInteger start=self.page*[self barsPerPage],end=std::min([self barCount],start+[self barsPerPage]);CGFloat width=(PAGE_W-70)/2,ht=78;
    for(NSInteger i=start;i<end;i++){NSInteger j=i-start;CGFloat x=35+(j%2)*width,y=86+(j/2)*ht;auto&b=(*self.chart)[i];BOOL playing=self.beat*DIV>=b.measure.start&&self.beat*DIV<b.measure.start+b.measure.len;
        if(!self.printMode&&playing){[rgb(220,242,235)setFill];NSRectFill(NSMakeRect(x,y,width-6,ht-4));}
        [rgb(215,220,221)setStroke];scoreLine(x,y+ht-5,x+width-10,y+ht-5,.65);scoreText([NSString stringWithFormat:@"%ld",(long)i+1],x+4,y+2,9,rgb(101,111,113),YES);
        NSString*c=self.chordEdits[@(i)]?:displayChord(b);NSDictionary*attr=@{NSFontAttributeName:[NSFont systemFontOfSize:20 weight:NSFontWeightSemibold],NSForegroundColorAttributeName:rgb(24,58,50)};[c drawInRect:NSMakeRect(x+6,y+14,width-20,28)withAttributes:attr];
        NSString*ly=self.lyrics[@(i)]?:@"";if(ly.length){[ly drawInRect:NSMakeRect(x+6,y+43,width-20,30)withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:13],NSForegroundColorAttributeName:rgb(30,34,38)}];}else if(!self.printMode){scoreText(@"—",x+7,y+46,12,rgb(175,181,183));}
    }}
- (void)clef:(BOOL)bass x:(CGFloat)x top:(CGFloat)y{NSString*g=bass?@"𝄢":@"𝄞";NSFont*f=[NSFont fontWithName:@"Apple Symbols" size:bass?30:37]?:[NSFont systemFontOfSize:bass?30:37];[g drawAtPoint:NSMakePoint(x,y-(bass?2:11)) withAttributes:@{NSFontAttributeName:f,NSForegroundColorAttributeName:[NSColor blackColor]}];}
- (CGFloat)signature:(Key)key meter:(Meter)meter showKey:(BOOL)showKey showMeter:(BOOL)showMeter bass:(BOOL)bass x:(CGFloat)x top:(CGFloat)y{
    CGFloat start=x;if(showKey&&key.fifths){static int sharpT[]={8,5,9,6,3,7,4},flatT[]={4,7,3,6,2,5,1},sharpB[]={6,3,7,4,1,5,2},flatB[]={2,5,1,4,0,3,-1};for(int i=0;i<std::abs(key.fifths);i++){int d=key.fifths>0?(bass?sharpB[i]:sharpT[i]):(bass?flatB[i]:flatT[i]);scoreText(key.fifths>0?@"♯":@"♭",x,y+32-d*4-10,15,[NSColor blackColor],YES);x+=9;}x+=3;}
    if(showMeter){scoreText([NSString stringWithFormat:@"%d",meter.num],x,y-2,16,[NSColor blackColor],YES);scoreText([NSString stringWithFormat:@"%d",meter.den],x,y+15,16,[NSColor blackColor],YES);x+=22;}return x-start;}
- (void)drawRest:(const Symbol&)s x:(CGFloat)x top:(CGFloat)y{[[NSColor blackColor]setFill];[[NSColor blackColor]setStroke];CGFloat cy=y+16;if(s.measureRest||s.base==32){NSRectFill(NSMakeRect(x-4,y+8,8,4));return;}if(s.base==16){NSRectFill(NSMakeRect(x-4,y+12,8,4));}else if(s.base==8){NSBezierPath*p=[NSBezierPath bezierPath];p.lineWidth=1.6;[p moveToPoint:NSMakePoint(x-2,cy-11)];[p lineToPoint:NSMakePoint(x+3,cy-4)];[p lineToPoint:NSMakePoint(x-3,cy+3)];[p curveToPoint:NSMakePoint(x+3,cy+12) controlPoint1:NSMakePoint(x+6,cy+2) controlPoint2:NSMakePoint(x-5,cy+11)];[p stroke];}else{[[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x-4,cy-7,5,5)]fill];scoreLine(x+1,cy-4,x-2,cy+9,1.3);int flags=s.base==4?1:s.base==2?2:3;for(int k=1;k<flags;k++)[[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x-5-k,cy-5+k*4,4,4)]fill];}if(s.dot)[[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x+8,cy,2.4,2.4)]fill];}
- (void)drawSymbol:(const Symbol&)s bar:(const Measure&)b x:(CGFloat)x top:(CGFloat)y bass:(BOOL)bass accidental:(std::map<int,int>&)acc beam:(const ciapo::engrave::Beam*)beam{
    if(s.rest){if(s.voice==0)[self drawRest:s x:x top:y];return;}if(s.pitches.empty())return;
    std::vector<int>di;for(int pitch:s.pitches)di.push_back(spelling(pitch,b.key.fifths).diatonic());int base=bass?18:30;double avg=std::accumulate(di.begin(),di.end(),0.)/di.size();BOOL up=beam?beam->up:(s.voice==0?avg<base+4:(s.voice%2==0));
    CGFloat extremeY=y+32-(up?di.back()-base:di.front()-base)*4,oppositeY=y+32-(up?di.front()-base:di.back()-base)*4;CGFloat stemX=x+(up?4.8:-4.8);int prev=-999;std::vector<int> accidentalLevels;
    for(size_t j=0;j<s.pitches.size();j++){auto pitch=spelling(s.pitches[j],b.key.fifths);int d=di[j]-base;CGFloat yy=y+32-d*4;CGFloat xx=x+(d==prev+1?(up?-6:6):0);prev=d;[[NSColor blackColor]setStroke];[[NSColor blackColor]setFill];
        for(int k=-2;k>=d;k-=2)scoreLine(xx-7,y+32-k*4,xx+7,y+32-k*4,.85);for(int k=10;k<=d;k+=2)scoreLine(xx-7,y+32-k*4,xx+7,y+32-k*4,.85);
        NSBezierPath*head=[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(xx-4.9,yy-3.1,9.8,6.2)];head.lineWidth=1.3;if(!self.printMode&&self.selectedPitch==s.pitches[j]&&self.selectedAt==b.start+s.at){[rgb(16,123,97)setFill];[rgb(16,123,97)setStroke];}if(s.base>=16)[head stroke];else[head fill];[[NSColor blackColor]setFill];[[NSColor blackColor]setStroke];
        int prevAlter=acc.count(di[j])?acc[di[j]]:keyAlter(pitch.step,b.key.fifths);if(prevAlter!=pitch.alter){NSString*a=pitch.alter==1?@"♯":pitch.alter==-1?@"♭":@"♮";int col=0;for(int other:accidentalLevels)if(std::abs(other-d)<4)col++;accidentalLevels.push_back(d);scoreText(a,xx-16-col*8,yy-10,15);acc[di[j]]=pitch.alter;}
        if(s.dot)[[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(xx+8,yy-1,2.5,2.5)]fill];
        if(s.tieIn||s.tieOut){NSBezierPath*tie=[NSBezierPath bezierPath];tie.lineWidth=.9;CGFloat ty=yy+(up?6:-6);if(s.tieOut){[tie moveToPoint:NSMakePoint(xx+4,ty)];[tie curveToPoint:NSMakePoint(xx+17,ty)controlPoint1:NSMakePoint(xx+7,ty+(up?4:-4))controlPoint2:NSMakePoint(xx+14,ty+(up?4:-4))];[tie stroke];}if(s.tieIn){[tie removeAllPoints];[tie moveToPoint:NSMakePoint(xx-16,ty)];[tie curveToPoint:NSMakePoint(xx-5,ty)controlPoint1:NSMakePoint(xx-13,ty+(up?4:-4))controlPoint2:NSMakePoint(xx-8,ty+(up?4:-4))];[tie stroke];}}
    }
    if(s.base<32){CGFloat tip=beam?beam->y:extremeY+(up?-25:25);scoreLine(stemX,oppositeY,stemX,tip,1.15);int flags=s.base==4?1:s.base==2?2:s.base==1?3:0;for(int f=0;!beam&&f<flags;f++){CGFloat yo=tip+(up?f*5:-f*5);NSBezierPath*p=[NSBezierPath bezierPath];p.lineWidth=1.55;[p moveToPoint:NSMakePoint(stemX,yo)];[p curveToPoint:NSMakePoint(stemX+8,yo+(up?13:-13))controlPoint1:NSMakePoint(stemX+12,yo+(up?6:-6))controlPoint2:NSMakePoint(stemX+11,yo+(up?9:-9))];[p stroke];}}
}
- (void)drawScore{
    Part&p=*self.part;NSInteger per=[self barsPerSystem],sys=[self systemsPerPage],first=self.page*[self barsPerPage];CGFloat gap=ciapo::engrave::staffGap(p),left=35,right=PAGE_W-35;
    for(NSInteger row=0;row<sys;row++){NSInteger begin=first+row*per;if(begin>=(NSInteger)p.measures.size())break;NSInteger end=std::min<NSInteger>(begin+per,p.measures.size());CGFloat top=ciapo::engrave::systemTop(p,(int)row);
        auto layouts=ciapo::engrave::layout(p,begin,end,75,right);
        for(auto&layout:layouts){auto&b=p.measures[layout.index];if(!self.printMode&&self.beat*DIV>=b.start&&self.beat*DIV<b.start+b.len){
                // Underlay the staff with paper-colored highlighting, never an opaque dark selection.
                [rgb(220,241,232)setFill];NSRectFill(NSMakeRect(layout.x+1,top-12,layout.w-2,p.staves==2?gap+55:54));
            }}
        for(int st=0;st<p.staves;st++){CGFloat y=top+st*gap;[rgb(37,43,43)setStroke];for(int k=0;k<5;k++)scoreLine(left,y+k*8,right,y+k*8,.72);[self clef:p.bass||st==1 x:left+7 top:y];}
        if(p.staves==2){[rgb(37,43,43)setStroke];scoreLine(left,top,left,top+gap+32,1.3);
            // Engraved grand-staff brace.
            NSBezierPath*brace=[NSBezierPath bezierPath];brace.lineWidth=1.6;CGFloat mid=top+(gap+32)/2;[brace moveToPoint:NSMakePoint(left-3,top)];[brace curveToPoint:NSMakePoint(left-12,mid) controlPoint1:NSMakePoint(left-19,top+14) controlPoint2:NSMakePoint(left+1,mid-15)];[brace curveToPoint:NSMakePoint(left-3,top+gap+32) controlPoint1:NSMakePoint(left+1,mid+15) controlPoint2:NSMakePoint(left-19,top+gap+18)];[brace stroke];}
        for(auto&layout:layouts){NSInteger i=layout.index;auto&b=p.measures[i];BOOL key=i==begin||!(b.key==p.measures[i-1].key),meter=i==begin||!(b.meter==p.measures[i-1].meter);
            scoreText([NSString stringWithFormat:@"%ld",(long)i+1],layout.x+3,top-22,10,rgb(100,111,108),YES);
            for(int st=0;st<p.staves;st++){CGFloat y=top+st*gap;[self signature:b.key meter:b.meter showKey:key showMeter:meter bass:p.bass||st==1 x:layout.x+4 top:y];std::map<int,int>acc;
                auto beams=ciapo::engrave::beams(p,i,st,y);std::map<const Symbol*,const ciapo::engrave::Beam*>beamFor;for(auto&beam:beams)for(auto*s:beam.notes)beamFor[s]=&beam;
                std::vector<const Symbol*>ordered;for(auto&s:p.symbols[i])if(s.staff==st)ordered.push_back(&s);std::stable_sort(ordered.begin(),ordered.end(),[](auto*a,auto*b){return std::tie(a->at,a->voice)<std::tie(b->at,b->voice);});
                for(auto*s:ordered){CGFloat noteX=s->measureRest?layout.x+layout.pad+(layout.w-layout.pad)/2:layout.position(s->at);CGFloat delta=s->voice>0?(s->voice%2==1?-2.5:2.5):0;[self drawSymbol:*s bar:b x:noteX+delta top:y bass:p.bass||st==1 accidental:acc beam:beamFor.count(s)?beamFor[s]:nullptr];}
                [[NSColor blackColor]setFill];for(auto&beam:beams){auto stem=[&](const Symbol*s){return layout.position(s->at)+(s->voice>0?(s->voice%2==1?-2.5:2.5):0)+(beam.up?4.8:-4.8);};CGFloat lo=stem(beam.notes.front()),hi=stem(beam.notes.back());CGFloat base=beam.y;NSRectFill(NSMakeRect(lo,base-(beam.up?0:3.1),std::max<CGFloat>(1,hi-lo+1),3.1));
                    for(int level=2;level<=3;level++){CGFloat by=base+(beam.up?1:-1)*5*(level-1)-(beam.up?0:2.7);for(size_t k=0;k<beam.notes.size();k++){auto*s=beam.notes[k];if(ciapo::engrave::flags(*s)<level)continue;CGFloat x=stem(s);BOOL prev=k>0&&ciapo::engrave::flags(*beam.notes[k-1])>=level,next=k+1<beam.notes.size()&&ciapo::engrave::flags(*beam.notes[k+1])>=level;if(next){NSRectFill(NSMakeRect(x,by,std::max<CGFloat>(1,stem(beam.notes[k+1])-x+1),2.7));}else if(!prev){CGFloat stub=k+1<beam.notes.size()?std::min<CGFloat>(9,(stem(beam.notes[k+1])-x)*.44):std::min<CGFloat>(9,(x-stem(beam.notes[k-1]))*.44);NSRectFill(NSMakeRect(k+1<beam.notes.size()?x:x-stub,by,std::max<CGFloat>(1,stub),2.7));}}}
                }
            }
            [rgb(42,44,47)setStroke];CGFloat x=layout.x+layout.w;scoreLine(x,top,x,top+(p.staves-1)*gap+32,i==p.measures.size()-1?1.8:.85);
            if(!self.printMode&&self.beat*DIV>=b.start&&self.beat*DIV<b.start+b.len){CGFloat beatX=layout.position(std::clamp<Unit>(llround(self.beat*DIV-b.start),0,b.len));[rgb(24,132,103)setStroke];[rgb(24,132,103)setFill];scoreLine(beatX,top-10,beatX,top-2,1.35);NSBezierPath*mark=[NSBezierPath bezierPath];[mark moveToPoint:NSMakePoint(beatX-3,top-11)];[mark lineToPoint:NSMakePoint(beatX+3,top-11)];[mark lineToPoint:NSMakePoint(beatX,top-6)];[mark closePath];[mark fill];}
        }
    }}
- (void)mouseDown:(NSEvent*)e{
    if(![self barCount])return;NSPoint point=[self convertPoint:e.locationInWindow fromView:nil];NSRect page=[self paperInView];if(!NSPointInRect(point,page))return;CGFloat z=page.size.width/PAGE_W,x=(point.x-page.origin.x)/z,y=(point.y-page.origin.y)/z;NSInteger idx=-1;
    if(self.lead){int row=(int)floor((y-86)/78),col=x>=PAGE_W/2?1:0;if(row>=0&&row<6&&x>=35&&x<PAGE_W-35)idx=self.page*12+row*2+col;if(idx<0||idx>=[self barCount])return;if(e.clickCount>=2&&self.editBar){self.editBar(idx);return;}if(self.seek)self.seek((double)(*self.chart)[idx].measure.start/DIV);return;}
    Part&p=*self.part;NSInteger per=[self barsPerSystem];int row=(int)floor((y-89)/ciapo::engrave::rowHeight(p));if(row<0||row>=[self systemsPerPage]||x<35||x>PAGE_W-35)return;NSInteger begin=self.page*[self barsPerPage]+row*per,end=std::min<NSInteger>(begin+per,p.measures.size());if(begin>=end)return;auto layouts=ciapo::engrave::layout(p,begin,end,75,PAGE_W-35);CGFloat top=ciapo::engrave::systemTop(p,row),gap=ciapo::engrave::staffGap(p);idx=begin;for(auto&l:layouts){idx=l.index;if(x<l.x+l.w)break;}
    if(e.clickCount>=2&&self.editNote){double best=1e9;Unit hitAt=0;int hitPitch=-1;for(auto&l:layouts){auto&b=p.measures[l.index];for(int st=0;st<p.staves;st++){auto beams=ciapo::engrave::beams(p,l.index,st,top+st*gap);std::map<const Symbol*,bool>dirs;for(auto&beam:beams)for(auto*s:beam.notes)dirs[s]=beam.up;for(auto&s:p.symbols[l.index])if(s.staff==st&&!s.rest&&!s.pitches.empty()){CGFloat nx=l.position(s.at)+(s.voice>0?(s.voice%2==1?-2.5:2.5):0);int base=p.bass||st==1?18:30;int prev=-999;double avg=0;for(int pitch:s.pitches)avg+=spelling(pitch,b.key.fifths).diatonic();avg/=s.pitches.size();BOOL up=dirs.count(&s)?dirs[&s]:(s.voice==0?avg<base+4:s.voice%2==0);for(int pitch:s.pitches){int d=spelling(pitch,b.key.fifths).diatonic()-base;CGFloat ny=top+st*gap+32-d*4,px=nx+(d==prev+1?(up?-6:6):0);prev=d;double dist=pow((x-px)/10.,2)+pow((y-ny)/6.,2);if(dist<best){best=dist;hitPitch=pitch;hitAt=b.start+s.at;}}}}}
        if(best<=1.8){self.selectedPitch=hitPitch;self.selectedAt=hitAt;[self setNeedsDisplay:YES];self.editNote(hitAt,hitPitch,NO);}else self.editNote(p.measures[idx].start,-1,YES);return;}
    if(self.seek)self.seek((double)p.measures[idx].start/DIV);
}
- (NSData*)pdfData{if(![self barCount])return nil;PDFDocument*pdf=[PDFDocument new];NotationView*copy=[[NotationView alloc]initWithFrame:NSMakeRect(0,0,PAGE_W,PAGE_H)];copy.part=self.part;copy.chart=self.chart;copy.chordEdits=self.chordEdits;copy.lyrics=self.lyrics;copy.songTitle=self.songTitle;copy.lead=self.lead;copy.printMode=YES;copy.beat=-100;copy.selectedPitch=-1;
    for(NSInteger i=0;i<[copy pageCount];i++){copy.page=i;NSData*d=[copy dataWithPDFInsideRect:copy.bounds];PDFDocument*one=[[PDFDocument alloc]initWithData:d];PDFPage*p=[one pageAtIndex:0];if(!p)return nil;[pdf insertPage:p atIndex:pdf.pageCount];}return [pdf dataRepresentation];}
@end
