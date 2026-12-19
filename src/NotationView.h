#pragma once
#import <PDFKit/PDFKit.h>
#include "Score.hpp"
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
- (NSInteger)barsPerSystem{return self.part&&self.part->staves==2?3:4;}
- (NSInteger)systemsPerPage{return self.part&&self.part->staves==2?3:5;}
- (NSInteger)barsPerPage{return self.lead?12:[self barsPerSystem]*[self systemsPerPage];}
- (NSInteger)barCount{return self.lead?(self.chart?(NSInteger)self.chart->size():0):(self.part?(NSInteger)self.part->measures.size():0);}
- (NSInteger)pageCount{return std::max<NSInteger>(1,([self barCount]+[self barsPerPage]-1)/[self barsPerPage]);}
- (NSInteger)pageForBeat:(double)b{Unit u=llround(b*DIV);NSInteger n=[self barCount];for(NSInteger i=0;i<n;i++){auto m=self.lead?(*self.chart)[i].measure:self.part->measures[i];if(u<m.start+m.len)return i/[self barsPerPage];}return std::max<NSInteger>(0,[self pageCount]-1);}
- (NSRect)paperInView{CGFloat z=std::min(self.bounds.size.width/PAGE_W,self.bounds.size.height/PAGE_H);return NSMakeRect((self.bounds.size.width-PAGE_W*z)/2,(self.bounds.size.height-PAGE_H*z)/2,PAGE_W*z,PAGE_H*z);}
- (void)drawRect:(NSRect)dirty{(void)dirty;[rgb(24,28,34)setFill];NSRectFill(self.bounds);NSRect page=[self paperInView];[NSGraphicsContext saveGraphicsState];NSAffineTransform*t=[NSAffineTransform transform];[t translateXBy:page.origin.x yBy:page.origin.y];[t scaleBy:page.size.width/PAGE_W];[t concat];[[NSColor whiteColor]setFill];NSRectFill(NSMakeRect(0,0,PAGE_W,PAGE_H));if(![self barCount]){scoreText(@"Apri un MIDI per generare la partitura",35,50,20,dim(),YES);[NSGraphicsContext restoreGraphicsState];return;}
    NSString*title=self.songTitle.length?self.songTitle:@"Partitura MIDI";if(title.length>56)title=[[title substringToIndex:55]stringByAppendingString:@"…"];scoreText(title,35,23,22,rgb(26,35,39),YES);
    NSString*sub=self.lead?@"ACCORDI E TESTO":ns(self.part->name);scoreText(sub,36,53,11,rgb(88,100,106),YES);
    NSString*pg=[NSString stringWithFormat:@"%ld / %ld",(long)self.page+1,(long)[self pageCount]];scoreText(pg,PAGE_W-90,32,12,rgb(88,100,106));[rgb(196,206,207)setStroke];scoreLine(35,72,PAGE_W-35,72,.6);
    if(self.lead)[self drawLead];else [self drawScore];
    scoreText(@"Ciapò Studio",36,PAGE_H-25,9,rgb(101,111,113));if(self.lead)scoreText(@"Accordi suggeriti dal MIDI · rivedere il testo e l'armonia",PAGE_W-355,PAGE_H-25,9,rgb(101,111,113));else scoreText(@"Trascrizione da MIDI · notazione quantizzata",PAGE_W-275,PAGE_H-25,9,rgb(101,111,113));[NSGraphicsContext restoreGraphicsState];}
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
- (void)drawSymbol:(const Symbol&)s bar:(const Measure&)b x:(CGFloat)x top:(CGFloat)y bass:(BOOL)bass accidental:(std::map<int,int>&)acc{
    if(s.rest){if(s.voice==0)[self drawRest:s x:x top:y];return;}if(s.pitches.empty())return;
    std::vector<int>di;for(int pitch:s.pitches)di.push_back(spelling(pitch,b.key.fifths).diatonic());int base=bass?18:30;double avg=std::accumulate(di.begin(),di.end(),0.)/di.size();BOOL up=s.voice==0?avg<base+4:(s.voice%2==0);
    CGFloat extremeY=y+32-(up?di.back()-base:di.front()-base)*4,oppositeY=y+32-(up?di.front()-base:di.back()-base)*4;CGFloat stemX=x+(up?4.8:-4.8);int prev=-999;
    for(size_t j=0;j<s.pitches.size();j++){auto pitch=spelling(s.pitches[j],b.key.fifths);int d=di[j]-base;CGFloat yy=y+32-d*4;CGFloat xx=x+(d==prev+1?(up?-6:6):0);prev=d;[[NSColor blackColor]setStroke];[[NSColor blackColor]setFill];
        for(int k=-2;k>=d;k-=2)scoreLine(xx-7,y+32-k*4,xx+7,y+32-k*4,.85);for(int k=10;k<=d;k+=2)scoreLine(xx-7,y+32-k*4,xx+7,y+32-k*4,.85);
        NSBezierPath*head=[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(xx-4.9,yy-3.1,9.8,6.2)];head.lineWidth=1.3;if(!self.printMode&&self.selectedPitch==s.pitches[j]&&self.selectedAt==b.start+s.at){[rgb(16,123,97)setFill];[rgb(16,123,97)setStroke];}if(s.base>=16)[head stroke];else[head fill];[[NSColor blackColor]setFill];[[NSColor blackColor]setStroke];
        int prevAlter=acc.count(di[j])?acc[di[j]]:keyAlter(pitch.step,b.key.fifths);if(prevAlter!=pitch.alter){NSString*a=pitch.alter==1?@"♯":pitch.alter==-1?@"♭":@"♮";scoreText(a,xx-17,yy-11,14);acc[di[j]]=pitch.alter;}
        if(s.dot)[[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(xx+8,yy-1,2.5,2.5)]fill];
        if(s.tieIn||s.tieOut){NSBezierPath*tie=[NSBezierPath bezierPath];tie.lineWidth=.9;CGFloat ty=yy+(up?6:-6);if(s.tieOut){[tie moveToPoint:NSMakePoint(xx+4,ty)];[tie curveToPoint:NSMakePoint(xx+17,ty)controlPoint1:NSMakePoint(xx+7,ty+(up?4:-4))controlPoint2:NSMakePoint(xx+14,ty+(up?4:-4))];[tie stroke];}if(s.tieIn){[tie removeAllPoints];[tie moveToPoint:NSMakePoint(xx-16,ty)];[tie curveToPoint:NSMakePoint(xx-5,ty)controlPoint1:NSMakePoint(xx-13,ty+(up?4:-4))controlPoint2:NSMakePoint(xx-8,ty+(up?4:-4))];[tie stroke];}}
    }
    if(s.base<32){CGFloat tip=extremeY+(up?-26:26);scoreLine(stemX,oppositeY,stemX,tip,1.15);int flags=s.base==4?1:s.base==2?2:s.base==1?3:0;for(int f=0;f<flags;f++){CGFloat yo=tip+(up?f*5:-f*5);NSBezierPath*p=[NSBezierPath bezierPath];p.lineWidth=1.55;[p moveToPoint:NSMakePoint(stemX,yo)];[p curveToPoint:NSMakePoint(stemX+8,yo+(up?13:-13))controlPoint1:NSMakePoint(stemX+12,yo+(up?6:-6))controlPoint2:NSMakePoint(stemX+11,yo+(up?9:-9))];[p stroke];}}
}
- (void)drawScore{
    Part&p=*self.part;NSInteger per=[self barsPerSystem],sys=[self systemsPerPage],first=self.page*[self barsPerPage];CGFloat rowH=p.staves==2?158:95,space=68;CGFloat x=35,endX=PAGE_W-35;
    for(NSInteger row=0;row<sys;row++){NSInteger begin=first+row*per;if(begin>=(NSInteger)p.measures.size())break;NSInteger end=std::min<NSInteger>(begin+per,p.measures.size());
        CGFloat top=98+row*rowH;for(int st=0;st<p.staves;st++){CGFloat y=top+st*space;[rgb(32,34,36)setStroke];for(int k=0;k<5;k++)scoreLine(x,y+k*8,endX,y+k*8,.75);[self clef:p.bass||st==1 x:x+3 top:y];}
        if(p.staves==2){[rgb(38,42,44)setStroke];scoreLine(x,top,x,top+space+32,1.5);}
        CGFloat firstX=x+36;CGFloat totalW=endX-firstX;std::vector<double>weights;double sum=0;for(NSInteger i=begin;i<end;i++){std::set<Unit>onsets;for(auto&s:p.symbols[i])if(!s.rest)onsets.insert(s.at);double w=1.0+.065*onsets.size();weights.push_back(w);sum+=w;}
        CGFloat xx=firstX;
        for(NSInteger i=begin;i<end;i++){auto&b=p.measures[i];CGFloat bw=totalW*weights[i-begin]/sum;BOOL key=i==begin||!(b.key==p.measures[i-1].key);BOOL meter=i==begin||!(b.meter==p.measures[i-1].meter);CGFloat pad=10+(key?std::abs(b.key.fifths)*9+3:0)+(meter?22:0);
            if(!self.printMode&&self.beat*DIV>=b.start&&self.beat*DIV<b.start+b.len){[[rgb(80,190,154)colorWithAlphaComponent:.12]setFill];NSRectFill(NSMakeRect(xx+1,top-12,bw-2,p.staves==2?space+57:54));}
            scoreText([NSString stringWithFormat:@"%ld",(long)i+1],xx+2,top-20,9,rgb(110,115,116));
            for(int st=0;st<p.staves;st++){CGFloat y=top+st*space;[self signature:b.key meter:b.meter showKey:key showMeter:meter bass:p.bass||st==1 x:xx+4 top:y];std::map<int,int>acc;
                std::vector<const Symbol*> ordered;for(auto&s:p.symbols[i])if(s.staff==st)ordered.push_back(&s);std::stable_sort(ordered.begin(),ordered.end(),[](auto*a,auto*b){return std::tie(a->at,a->voice)<std::tie(b->at,b->voice);});
                for(auto*s:ordered){CGFloat noteX=xx+pad+8+(bw-pad-18)*((double)s->at/b.len);if(s->measureRest)noteX=xx+pad+(bw-pad)/2;[self drawSymbol:*s bar:b x:noteX top:y bass:p.bass||st==1 accidental:acc];}
            }[rgb(42,44,47)setStroke];scoreLine(xx+bw,top,xx+bw,top+(p.staves-1)*space+32,.8);xx+=bw;
        }
    }}
- (void)mouseDown:(NSEvent*)e{if(![self barCount])return;NSPoint point=[self convertPoint:e.locationInWindow fromView:nil];NSRect page=[self paperInView];if(!NSPointInRect(point,page))return;CGFloat z=page.size.width/PAGE_W,x=(point.x-page.origin.x)/z,y=(point.y-page.origin.y)/z;NSInteger idx=-1;if(self.lead){int row=(int)floor((y-86)/78),col=x>=PAGE_W/2?1:0;if(row>=0&&row<6&&x>=35&&x<PAGE_W-35)idx=self.page*12+row*2+col;}else{CGFloat rowH=self.part->staves==2?158:95;int row=(int)floor((y-86)/rowH);if(row>=0&&row<[self systemsPerPage]&&x>=35&&x<PAGE_W-35){NSInteger begin=self.page*[self barsPerPage]+row*[self barsPerSystem],end=std::min<NSInteger>(begin+[self barsPerSystem],[self barCount]);idx=begin;double total=0;std::vector<double>w;for(NSInteger i=begin;i<end;i++){std::set<Unit>o;for(auto&s:self.part->symbols[i])if(!s.rest)o.insert(s.at);w.push_back(1+.065*o.size());total+=w.back();}CGFloat pos=71;for(NSInteger i=begin;i<end;i++){pos+=(PAGE_W-35-71)*w[i-begin]/total;idx=i;if(x<pos)break;}}}
    if(idx<0||idx>=[self barCount])return;if(self.lead&&e.clickCount>=2&&self.editBar){self.editBar(idx);return;}
    if(!self.lead&&self.editNote&&e.clickCount>=2){
        Part&p=*self.part;NSInteger per=[self barsPerSystem],row=(idx-self.page*[self barsPerPage])/per;
        NSInteger begin=self.page*[self barsPerPage]+row*per,end=std::min<NSInteger>(begin+per,p.measures.size());
        CGFloat top=98+row*(p.staves==2?158:95),xx=71;std::vector<double>w;double total=0;
        for(NSInteger i=begin;i<end;i++){std::set<Unit>o;for(auto&s:p.symbols[i])if(!s.rest)o.insert(s.at);w.push_back(1+.065*o.size());total+=w.back();}
        double best=1e9;Unit hitAt=0;int hitPitch=-1;
        for(NSInteger i=begin;i<end;i++){auto&b=p.measures[i];CGFloat bw=(PAGE_W-35-71)*w[i-begin]/total;BOOL key=i==begin||!(b.key==p.measures[i-1].key),meter=i==begin||!(b.meter==p.measures[i-1].meter);CGFloat pad=10+(key?std::abs(b.key.fifths)*9+3:0)+(meter?22:0);
            for(auto&s:p.symbols[i])if(!s.rest&&!s.pitches.empty()){CGFloat nx=xx+pad+8+(bw-pad-18)*((double)s.at/b.len);int base=p.bass||s.staff==1?18:30;int prev=-999;double avg=0;for(int pitch:s.pitches)avg+=spelling(pitch,b.key.fifths).diatonic();avg/=s.pitches.size();BOOL up=s.voice==0?avg<base+4:s.voice%2==0;
                for(int pitch:s.pitches){int d=spelling(pitch,b.key.fifths).diatonic()-base;CGFloat ny=top+s.staff*68+32-d*4,px=nx+(d==prev+1?(up?-6:6):0);prev=d;double dist=pow((x-px)/9.,2)+pow((y-ny)/5.,2);if(dist<best){best=dist;hitPitch=pitch;hitAt=b.start+s.at;}}
            }
            if(i==idx&&best>1.8){hitAt=b.start+std::clamp<Unit>(llround((x-xx-pad-8)/std::max<CGFloat>(1,bw-pad-18)*b.len),0,b.len-1);}
            xx+=bw;
        }
        if(best<=1.8){self.selectedPitch=hitPitch;self.selectedAt=hitAt;[self setNeedsDisplay:YES];self.editNote(hitAt,hitPitch,NO);}else self.editNote(p.measures[idx].start,-1,YES);return;
    }
    auto bar=self.lead?(*self.chart)[idx].measure:self.part->measures[idx];if(self.seek)self.seek((double)bar.start/DIV);}
- (NSData*)pdfData{if(![self barCount])return nil;PDFDocument*pdf=[PDFDocument new];NotationView*copy=[[NotationView alloc]initWithFrame:NSMakeRect(0,0,PAGE_W,PAGE_H)];copy.part=self.part;copy.chart=self.chart;copy.chordEdits=self.chordEdits;copy.lyrics=self.lyrics;copy.songTitle=self.songTitle;copy.lead=self.lead;copy.printMode=YES;copy.beat=-100;copy.selectedPitch=-1;
    for(NSInteger i=0;i<[copy pageCount];i++){copy.page=i;NSData*d=[copy dataWithPDFInsideRect:copy.bounds];PDFDocument*one=[[PDFDocument alloc]initWithData:d];PDFPage*p=[one pageAtIndex:0];if(!p)return nil;[pdf insertPage:p atIndex:pdf.pageCount];}return [pdf dataRepresentation];}
@end
