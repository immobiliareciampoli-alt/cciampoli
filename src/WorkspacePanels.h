// Optional workspace windows share Studio's model rather than duplicating a project.
- (void)updateMainEditTools{
    for(NSView*v in self.regionTools.subviews)if(v.frame.origin.y>=30)v.hidden=(v==self.mainEditHint)?viewMode!=0:viewMode==0;
}
- (void)openTrackEditor:(id)sender{
    (void)sender;NSInteger i=[self selectedTrack];if(i<0||busy)return;double a=0,b=std::max(4.,(double)ciapo::region::trackEnd(working.tracks[i])/working.ppq);
    AudioClip*c=self.clips[@(i)];if(c){TempoClock clock(working);a=clock.beat(std::max(0.,c.startSeconds));b=clock.beat(c.endSeconds);}
    [self showRegionEditor:i start:a end:b];
}
- (void)showRegionEditor:(NSInteger)i start:(double)a end:(double)b{
    if(!loaded||busy||i<0||i>=(NSInteger)working.tracks.size())return;
    if(self.editorWindow)[self closeRegionEditor:nil];if(viewMode!=0){self.modeControl.selectedSegment=0;[self canvasMode:self.modeControl];}
    [self selectTrackIndex:i];
    NSPanel*w=[[NSPanel alloc]initWithContentRect:NSMakeRect(0,0,1000,530) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskResizable backing:NSBackingStoreBuffered defer:NO];
    w.releasedWhenClosed=NO;w.delegate=self;w.title=[NSString stringWithFormat:@"Editor di regione · %@",trackName(working,i)];w.minSize=NSMakeSize(900,340);w.appearance=self.window.appearance;self.editorWindow=w;
    NSView*root=w.contentView;root.wantsLayer=YES;root.layer.backgroundColor=rgb(19,23,29).CGColor;
    CGFloat W=root.bounds.size.width,H=root.bounds.size.height;
    NSView*bar=box(NSMakeRect(10,H-94,W-20,84),panel());bar.autoresizingMask=NSViewWidthSizable|NSViewMinYMargin;[root addSubview:bar];
    [bar addSubview:label(trackName(working,i),NSMakeRect(12,56,315,22),16,ink(),NSFontWeightSemibold)];
    NSButton*back=btn(@"Torna all’arrangiamento",NSMakeRect(W-230,51,196,29),self,@selector(closeRegionEditor:));back.autoresizingMask=NSViewMinXMargin;[bar addSubview:back];
    NSSegmentedControl*tools=[NSSegmentedControl segmentedControlWithLabels:@[@"Seleziona",@"Matita",@"Forbici"] trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(selectRegionTool:)];tools.frame=NSMakeRect(9,24,189,27);tools.selectedSegment=0;self.editorToolControl=tools;[bar addSubview:tools];
    NSArray<NSString*>*names=@[@"Split",@"Taglia",@"Copia",@"Incolla",@"Duplica",@"Elimina",@"Ritaglia"];
    SEL actions[]={@selector(splitRegion:),@selector(cutRegion:),@selector(copyRegion:),@selector(pasteRegion:),@selector(duplicateRegion:),@selector(deleteRegion:),@selector(trimRegion:)};
    for(NSUInteger j=0;j<names.count;j++)[bar addSubview:btn(names[j],NSMakeRect(200+j*67,24,65,27),self,actions[j])];
    [bar addSubview:btn(@"−",NSMakeRect(9,1,31,23),self,@selector(zoomOut:))];[bar addSubview:btn(@"+",NSMakeRect(42,1,31,23),self,@selector(zoomIn:))];[bar addSubview:btn(@"Adatta",NSMakeRect(75,1,66,23),self,@selector(zoomFit:))];[bar addSubview:btn(@"Sposta…",NSMakeRect(144,1,78,23),self,@selector(moveRegion:))];[bar addSubview:btn(@"Annulla",NSMakeRect(225,1,72,23),self,@selector(undoEdit:))];
    NSButton*save=btn(@"Salva progetto",NSMakeRect(W-155,4,121,29),self,@selector(saveProject:));save.autoresizingMask=NSViewMinXMargin;[bar addSubview:save];self.editorGridMenu=[self pianoGridMenuAt:NSMakeRect(300,1,116,23)];[bar addSubview:self.editorGridMenu];self.editorQuantizeButton=btn(@"Quantizza…",NSMakeRect(420,1,100,23),self,@selector(pianoQuantizeDialog:));[bar addSubview:self.editorQuantizeButton];self.editorVelocityButton=btn(@"Velocity…",NSMakeRect(522,1,89,23),self,@selector(pianoVelocityDialog:));[bar addSubview:self.editorVelocityButton];self.editorRangeLabel=label(@"",NSMakeRect(420,4,310,19),11,dim());[bar addSubview:self.editorRangeLabel];
    NSScrollView*scroll=[[NSScrollView alloc]initWithFrame:NSMakeRect(10,10,W-20,H-110)];scroll.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;scroll.hasVerticalScroller=YES;scroll.drawsBackground=NO;[root addSubview:scroll];
    Canvas*cv=[[Canvas alloc]initWithFrame:scroll.bounds];cv.midi=&working;cv.clips=self.clips;cv.track=i;cv.trackOrder=&visibleTracks;cv.trackIcons=self.trackIcons;cv.overview=NO;cv.beat=cursor;
    __weak Studio*ws=self;cv.seek=^(double b){[ws seek:b resume:YES];};cv.selectTrack=^(NSInteger idx){[ws selectTrackIndex:idx];};cv.rangeChanged=^{[ws updateRangeLabel];};cv.splitAt=^(double b){[ws splitAtBeat:b];};cv.regionMenu=^NSMenu*(NSInteger idx){return [ws contextMenuForTrack:idx includeRegions:YES];};cv.moveAudioRegion=^(NSInteger from,NSInteger to,double x,double z,double dest){[ws moveDraggedAudioFrom:from to:to start:x end:z destination:dest];};[self wirePianoCanvas:cv];
    cv.selectionTrack=i;cv.selectionStart=a;cv.selectionEnd=b;double total=std::max(4.,(double)working.end()/working.ppq),span=std::max(2.,(b-a)*1.5);cv.zoom=std::clamp(total/span,1.,64.);cv.originBeat=std::max(0.,a-(b-a)*.15);
    scroll.documentView=cv;self.editorCanvas=cv;self.canvas=cv;[cv resizeRows];[self syncPianoTools];[self updateRangeLabel];
    [w center];[w makeKeyAndOrderFront:nil];[self message:@"Editor aperto · tutte le modifiche appartengono al progetto corrente"];
}
- (void)closeRegionEditor:(id)sender{(void)sender;if(self.editorWindow)[self.editorWindow close];}
- (void)didCloseRegionEditor{
    Canvas*cv=self.editorCanvas;[cv cancelPianoInteraction];[self stopPianoPreview];self.editorWindow=nil;self.editorCanvas=nil;self.editorRangeLabel=nil;self.editorToolControl=nil;self.editorGridMenu=nil;self.editorQuantizeButton=nil;self.editorVelocityButton=nil;self.canvas=self.mainCanvas;
    if(cv&&cv.selectionTrack==[self selectedTrack]&&[cv hasRange]){self.canvas.selectionTrack=cv.selectionTrack;self.canvas.selectionStart=cv.selectionStart;self.canvas.selectionEnd=cv.selectionEnd;}
    [self syncInspector];[self.canvas setNeedsDisplay:YES];[self updateRangeLabel];[self.window makeKeyAndOrderFront:nil];
}
- (void)toggleMixer:(id)sender{
    (void)sender;if(self.mixerWindow){[self.mixerWindow close];return;}
    NSPanel*w=[[NSPanel alloc]initWithContentRect:NSMakeRect(0,0,1130,440)styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskResizable backing:NSBackingStoreBuffered defer:NO];
    w.releasedWhenClosed=NO;w.title=@"Ciapò Studio · Mixer multicanale";w.minSize=NSMakeSize(660,440);w.delegate=self;w.appearance=self.window.appearance;self.mixerWindow=w;
    NSView*root=w.contentView;root.wantsLayer=YES;root.layer.backgroundColor=rgb(19,23,29).CGColor;CGFloat W=root.bounds.size.width,H=root.bounds.size.height;
    NSTextField*h=label(@"Mixer",NSMakeRect(14,H-39,145,27),19,ink(),NSFontWeightSemibold);h.autoresizingMask=NSViewMinYMargin;[root addSubview:h];
    NSButton*close=btn(@"Chiudi mixer",NSMakeRect(W-135,H-39,120,28),self,@selector(toggleMixer:));close.autoresizingMask=NSViewMinXMargin|NSViewMinYMargin;[root addSubview:close];
    NSScrollView*scroll=[[NSScrollView alloc]initWithFrame:NSMakeRect(9,9,W-18,H-57)];scroll.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;scroll.hasHorizontalScroller=YES;scroll.autohidesScrollers=NO;scroll.drawsBackground=NO;[root addSubview:scroll];self.mixerScroll=scroll;
    self.mixerSignature=nil;[self refreshMixerPanel];[self installMixerTaps];[w center];[w makeKeyAndOrderFront:nil];
}
- (void)refreshMixerPanel{
    if(!self.mixerWindow||!self.mixerScroll)return;
    NSMutableString*signature=[NSMutableString string];for(size_t i:visibleTracks){ChannelStrip*s=self.strips[@(i)];[signature appendFormat:@"%lu:%@:%lu;",(unsigned long)i,trackName(working,i),(unsigned long)s.fx.count];}
    if(![signature isEqual:self.mixerSignature]){
        self.mixerSignature=[signature copy];self.mixerCards=[NSMutableDictionary dictionary];
        CGFloat width=154,cardHeight=360;NSView*doc=[[NSView alloc]initWithFrame:NSMakeRect(0,0,std::max<CGFloat>(self.mixerScroll.contentSize.width,width*(visibleTracks.size()+1)),cardHeight)];
        NSUInteger j=0;
        for(size_t i:visibleTracks){ChannelStrip*s=self.strips[@(i)];if(!s)continue;
            NSView*card=box(NSMakeRect(j*width+2,2,width-5,cardHeight-4),rgb(35,42,49));[doc addSubview:card];self.mixerCards[@(i)]=card;
            NSView*band=box(NSMakeRect(7,cardHeight-14,width-20,4),trackColor(j));[card addSubview:band];[card addSubview:label([NSString stringWithFormat:@"%@ %@",[self trackIcon:i],trackName(working,i)],NSMakeRect(9,cardHeight-38,width-23,19),12,ink(),NSFontWeightSemibold)];
            [card addSubview:label(self.clips[@(i)]?@"Audio":s.instrument.name?:@"MIDI",NSMakeRect(9,cardHeight-56,width-23,16),10,dim())];
            NSButton*fx=btn(@"FX ＋",NSMakeRect(8,cardHeight-88,width-21,27),self,@selector(rowFX:));fx.identifier=@"fxButton";fx.tag=i;[card addSubview:fx];
            NSSlider*pan=[NSSlider sliderWithValue:s.pan minValue:-1 maxValue:1 target:self action:@selector(rowMixSlider:)];pan.frame=NSMakeRect(10,cardHeight-116,width-24,20);pan.tag=i*10+2;pan.continuous=YES;[card addSubview:pan];
            NSTextField*panLabel=label(@"C",NSMakeRect(10,cardHeight-136,width-24,17),11,dim());panLabel.identifier=@"panValue";panLabel.alignment=NSTextAlignmentCenter;[card addSubview:panLabel];
            NSSlider*gain=[NSSlider sliderWithValue:s.gainDB minValue:-60 maxValue:6 target:self action:@selector(rowMixSlider:)];gain.frame=NSMakeRect(35,61,31,151);gain.tag=i*10+1;gain.continuous=YES;[card addSubview:gain];
            CiapoMeter*meter=[[CiapoMeter alloc]initWithFrame:NSMakeRect(81,63,22,148)];meter.identifier=@"meter";[card addSubview:meter];
            for(int k=0;k<4;k++){NSString*t=@[@"0",@"−12",@"−30",@"−60"][k];CGFloat y=207-k*46;[card addSubview:label(t,NSMakeRect(108,y-7,35,15),9,dim())];}
            NSTextField*gainLabel=label(@"",NSMakeRect(9,41,width-23,18),12,ink(),NSFontWeightMedium);gainLabel.identifier=@"gainValue";gainLabel.alignment=NSTextAlignmentCenter;[card addSubview:gainLabel];
            NSButton*m=[NSButton checkboxWithTitle:@"Mute" target:self action:@selector(rowMixToggle:)];m.tag=i*10+1;m.frame=NSMakeRect(9,11,65,23);[card addSubview:m];NSButton*so=[NSButton checkboxWithTitle:@"Solo" target:self action:@selector(rowMixToggle:)];so.tag=i*10+2;so.frame=NSMakeRect(78,11,65,23);[card addSubview:so];j++;
        }
        NSView*masterCard=box(NSMakeRect(j*width+2,2,width-5,cardHeight-4),rgb(44,52,60));[doc addSubview:masterCard];self.mixerCards[@(-1)]=masterCard;
        [masterCard addSubview:label(@"MASTER",NSMakeRect(10,cardHeight-41,width-22,26),14,accent(),NSFontWeightSemibold)];
        NSSlider*master=[NSSlider sliderWithValue:self.master.doubleValue minValue:0 maxValue:1 target:self action:@selector(mixerMaster:)];master.frame=NSMakeRect(59,63,34,233);master.continuous=YES;master.identifier=@"masterFader";[masterCard addSubview:master];[masterCard addSubview:label(@"Uscita stereo",NSMakeRect(10,20,width-22,21),11,dim())];
        self.mixerScroll.documentView=doc;
    }
    for(size_t i:visibleTracks)[self refreshChannelControls:i skip:nil];
    for(NSView*v in self.mixerCards[@(-1)].subviews)if([v.identifier isEqual:@"masterFader"])((NSSlider*)v).doubleValue=self.master.doubleValue;
}
- (void)mixerMaster:(NSSlider*)sender{self.master.doubleValue=sender.doubleValue;[self masterChanged:nil];}
- (void)refreshChannelControls:(NSInteger)i skip:(NSView*)skip{
    ChannelStrip*s=self.strips[@(i)];if(!s||i<0||i>=(NSInteger)working.tracks.size())return;
    NSMutableArray<NSView*>*views=[NSMutableArray array];NSView*card=self.mixerCards[@(i)];if(card)[views addObject:card];
    for(size_t j=0;j<visibleTracks.size();j++)if(visibleTracks[j]==(size_t)i){NSView*row=[self.table viewAtColumn:0 row:j makeIfNecessary:NO];if(row)[views addObject:row];break;}
    for(NSView*view in views)for(NSView*v in view.subviews){if(v==skip)continue;
        if([v isKindOfClass:[NSSlider class]]){NSSlider*slider=(NSSlider*)v;slider.doubleValue=slider.tag%10==1?s.gainDB:s.pan;slider.enabled=!busy;}
        else if([v isKindOfClass:[NSButton class]]){NSButton*b=(NSButton*)v;if([v.identifier isEqual:@"fxButton"])b.title=[NSString stringWithFormat:@"FX %lu ＋",(unsigned long)(s.fx.count+(s.insert?1:0)+(s.eqOn?1:0)+(s.compOn?1:0))];else if(b.tag==i*10+1)b.state=working.tracks[i].muted?NSControlStateValueOn:NSControlStateValueOff;else if(b.tag==i*10+2)b.state=s.solo?NSControlStateValueOn:NSControlStateValueOff;b.enabled=!busy;if([b.identifier isEqual:@"muteToggle"]||[b.identifier isEqual:@"soloToggle"])[self styleTrackToggle:b];}
        else if([v.identifier isEqual:@"gainValue"])((NSTextField*)v).stringValue=[NSString stringWithFormat:@"%.1f dB",s.gainDB];
        else if([v.identifier isEqual:@"panValue"])((NSTextField*)v).stringValue=fabs(s.pan)<.02?@"C":[NSString stringWithFormat:@"%@ %.0f",s.pan<0?@"L":@"R",fabs(s.pan)*100];
    }
}
- (void)installMixerTaps{
    if(!self.mixerWindow||!sequenceValid)return;
    for(ChannelStrip*s in self.strips.allValues){if(s.meterTap||![self.engine.attachedNodes containsObject:s.mixer])continue;
        @try{__weak ChannelStrip*weak=s;[s.mixer installTapOnBus:0 bufferSize:1024 format:nil block:^(AVAudioPCMBuffer*b,AVAudioTime*t){(void)t;ChannelStrip*strip=weak;if(!strip||!b.floatChannelData)return;float peak[2]={};for(int c=0;c<2;c++){float*data=b.floatChannelData[std::min<int>(c,b.format.channelCount-1)];for(AVAudioFrameCount i=0;i<b.frameLength;i++)peak[c]=std::max(peak[c],fabsf(data[i]));}strip->peakL.store(peak[0],std::memory_order_relaxed);strip->peakR.store(peak[1],std::memory_order_relaxed);}];s.meterTap=YES;}@catch(NSException*x){NSLog(@"Meter: %@",x);}
    }
}
- (void)removeMixerTaps{
    for(ChannelStrip*s in self.strips.allValues){if(s.meterTap){@try{[s.mixer removeTapOnBus:0];}@catch(NSException*x){NSLog(@"Meter: %@",x);}s.meterTap=NO;}s->peakL.store(0);s->peakR.store(0);}
}
- (void)updateMixerMeters{
    if(!self.mixerWindow)return;for(NSNumber*i in self.mixerCards){ChannelStrip*s=self.strips[i];if(!s)continue;for(NSView*v in self.mixerCards[i].subviews)if([v isKindOfClass:[CiapoMeter class]]){CiapoMeter*m=(CiapoMeter*)v;float l=transportRunning?s->peakL.exchange(0):0,r=transportRunning?s->peakR.exchange(0):0;m.l=std::max(l,m.l*.84f);m.r=std::max(r,m.r*.84f);[m setNeedsDisplay:YES];}}
}
- (NSString*)trackIcon:(NSInteger)i{
    NSString*saved=self.trackIcons[@(i)];if(saved.length)return saved;NSString*n=trackName(working,i).lowercaseString;
    if(self.clips[@(i)])return [n containsString:@"voce"]||[n containsString:@"vocal"]?@"🎤":@"〰";
    if([n containsString:@"pian"]||[n containsString:@"keys"])return @"🎹";if([n containsString:@"drum"]||[n containsString:@"batter"])return @"🥁";if([n containsString:@"guit"]||[n containsString:@"chitar"])return @"🎸";if([n containsString:@"string"]||[n containsString:@"arch"])return @"🎻";return @"♪";
}
- (void)renameRow:(NSButton*)sender{[self selectTrackIndex:sender.tag];[self renameTrack:sender];}
- (void)chooseTrackIcon:(NSMenuItem*)item{
    NSArray*r=item.representedObject;if(busy||r.count!=2||!self.strips[r[0]])return;self.trackIcons[r[0]]=r[1];[self reloadTrackRows];[self syncInspector];self.mixerSignature=nil;[self refreshMixerPanel];
}
- (void)reorderTrack:(NSInteger)i insertion:(NSInteger)row{
    if(busy)return;auto it=std::find(visibleTracks.begin(),visibleTracks.end(),(size_t)i);if(it==visibleTracks.end())return;
    NSInteger from=it-visibleTracks.begin();row=std::clamp<NSInteger>(row,0,visibleTracks.size());visibleTracks.erase(it);if(row>from)row--;
    visibleTracks.insert(visibleTracks.begin()+row,i);lastSelectedTrack=i;[self.table reloadData];[self selectTrackIndex:i];[self.mainCanvas resizeRows];[self.mainCanvas setNeedsDisplay:YES];[self refreshMixerPanel];[self message:@"Ordine delle tracce aggiornato · audio e strumenti invariati"];
}
- (id<NSPasteboardWriting>)tableView:(NSTableView*)tableView pasteboardWriterForRow:(NSInteger)row{
    if(tableView!=self.table||busy||row<0||row>=(NSInteger)visibleTracks.size())return nil;NSPasteboardItem*item=[NSPasteboardItem new];[item setString:@(visibleTracks[row]).stringValue forType:@"it.ciapo.track-index"];return item;
}
- (NSDragOperation)tableView:(NSTableView*)tableView validateDrop:(id<NSDraggingInfo>)info proposedRow:(NSInteger)row proposedDropOperation:(NSTableViewDropOperation)operation{
    (void)operation;if(tableView!=self.table||busy||info.draggingSource!=self.table||![info.draggingPasteboard stringForType:@"it.ciapo.track-index"])return NSDragOperationNone;
    [tableView setDropRow:std::clamp<NSInteger>(row,0,visibleTracks.size()) dropOperation:NSTableViewDropAbove];return NSDragOperationMove;
}
- (BOOL)tableView:(NSTableView*)tableView acceptDrop:(id<NSDraggingInfo>)info row:(NSInteger)row dropOperation:(NSTableViewDropOperation)operation{
    (void)operation;if(tableView!=self.table||busy||info.draggingSource!=self.table)return NO;NSString*s=[info.draggingPasteboard stringForType:@"it.ciapo.track-index"];if(!s)return NO;[self reorderTrack:s.integerValue insertion:row];return YES;
}
- (void)moveTrackUp:(id)sender{(void)sender;NSInteger i=[self selectedTrack];auto p=std::find(visibleTracks.begin(),visibleTracks.end(),(size_t)i);if(p!=visibleTracks.end()&&p!=visibleTracks.begin())[self reorderTrack:i insertion:(p-visibleTracks.begin())-1];}
- (void)moveTrackDown:(id)sender{(void)sender;NSInteger i=[self selectedTrack];auto p=std::find(visibleTracks.begin(),visibleTracks.end(),(size_t)i);if(p!=visibleTracks.end()&&p+1!=visibleTracks.end())[self reorderTrack:i insertion:(p-visibleTracks.begin())+2];}

