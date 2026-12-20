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
    NSPanel*w=[[NSPanel alloc]initWithContentRect:NSMakeRect(0,0,1000,378)styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskResizable backing:NSBackingStoreBuffered defer:NO];
    w.releasedWhenClosed=NO;w.title=@"Ciapò Studio · Mixer";w.minSize=NSMakeSize(750,255);w.delegate=self;w.appearance=self.window.appearance;self.mixerWindow=w;
    NSView*root=w.contentView;root.wantsLayer=YES;root.layer.backgroundColor=rgb(25,28,30).CGColor;CGFloat W=root.bounds.size.width,H=root.bounds.size.height;
    NSScrollView*scroll=[[NSScrollView alloc]initWithFrame:NSMakeRect(8,8,W-16,H-16)];scroll.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;scroll.hasVerticalScroller=YES;scroll.autohidesScrollers=NO;scroll.drawsBackground=NO;[root addSubview:scroll];self.mixerScroll=scroll;
    self.mixerSignature=nil;[self refreshMixerPanel];[self installMixerTaps];[w center];[w makeKeyAndOrderFront:nil];
}
- (void)refreshMixerMaster{
    for(NSView*v in self.mixerCards[@(-1)].subviews){if([v.identifier isEqual:@"masterFader"]){NSSlider*m=(NSSlider*)v;m.doubleValue=self.master.doubleValue;m.enabled=!busy;}else if([v.identifier isEqual:@"masterValue"])((NSTextField*)v).stringValue=self.master.doubleValue<=.00001?@"−∞ dB":[NSString stringWithFormat:@"%.1f dB",20*log10(self.master.doubleValue)];}
}
- (void)refreshMixerPanel{
    if(!self.mixerWindow||!self.mixerScroll)return;
    CGFloat W=std::max<CGFloat>(710,self.mixerScroll.contentSize.width),rowW=W-10;
    NSMutableString*signature=[NSMutableString stringWithFormat:@"%.0f;",W];for(size_t i:visibleTracks){ChannelStrip*s=self.strips[@(i)];[signature appendFormat:@"%lu:%@:%lu;",(unsigned long)i,trackName(working,i),(unsigned long)s.fx.count];}
    if(![signature isEqual:self.mixerSignature]){
        CGFloat previousY=self.mixerScroll.contentView.bounds.origin.y;
        self.mixerSignature=[signature copy];self.mixerCards=[NSMutableDictionary dictionary];
        CGFloat rowH=60,header=30,masterH=58;CGFloat height=header+masterH+rowH*visibleTracks.size()+8;
        CiapoMixerList*doc=[[CiapoMixerList alloc]initWithFrame:NSMakeRect(0,0,W,std::max(height,self.mixerScroll.contentSize.height))];
        CGFloat nameW=std::clamp<CGFloat>(rowW*.25,158,250),xGain=nameW+14,xFX=rowW-112,available=xFX-xGain-28;
        CGFloat gainW=available*.45,panW=available*.27,meterW=available-gainW-panW,xPan=xGain+gainW+12,xMeter=xPan+panW+12;
        auto heading=[&](NSString*t,CGFloat x,CGFloat width){[doc addSubview:label(t,NSMakeRect(x+5,4,width-4,20),10,dim(),NSFontWeightSemibold)];};
        heading(@"TRACCIA",12,nameW);heading(@"VOLUME",xGain,gainW);heading(@"PAN",xPan,panW);heading(@"L / R",xMeter,meterW);heading(@"FX / M / S",xFX,112);
        NSView*masterCard=box(NSMakeRect(4,header,rowW,masterH-4),rgb(47,51,50));masterCard.layer.cornerRadius=5;[doc addSubview:masterCard];self.mixerCards[@(-1)]=masterCard;
        [masterCard addSubview:label(@"MASTER",NSMakeRect(14,29,nameW-18,18),13,accent(),NSFontWeightSemibold)];
        [masterCard addSubview:label(@"Uscita stereo",NSMakeRect(14,10,nameW-18,15),11,dim())];
        NSSlider*master=trackSlider(self.master.doubleValue,0,1,self,@selector(mixerMaster:));master.frame=NSMakeRect(xGain,9,xFX-xGain-88,24);master.identifier=@"masterFader";master.toolTip=@"Volume master";[masterCard addSubview:master];
        NSTextField*masterValue=label(@"",NSMakeRect(xFX-78,12,80,20),12,ink(),NSFontWeightMedium);masterValue.identifier=@"masterValue";[masterCard addSubview:masterValue];
        NSUInteger j=0;for(size_t i:visibleTracks){ChannelStrip*s=self.strips[@(i)];if(!s)continue;
            NSView*card=box(NSMakeRect(4,header+masterH+j*rowH,rowW,rowH-4),j%2?rgb(36,39,41):rgb(39,42,44));card.layer.cornerRadius=5;[doc addSubview:card];self.mixerCards[@(i)]=card;
            NSView*band=box(NSMakeRect(4,7,3,42),[trackColor(j) colorWithAlphaComponent:.72]);band.layer.cornerRadius=1.5;[card addSubview:band];
            NSTextField*name=label([NSString stringWithFormat:@"%@ %@",[self trackIcon:i],trackName(working,i)],NSMakeRect(14,30,nameW-16,20),13,ink(),NSFontWeightMedium);name.toolTip=trackName(working,i);[card addSubview:name];
            [card addSubview:label(self.clips[@(i)]?@"Audio":s.instrument.name?:@"MIDI",NSMakeRect(14,10,nameW-16,17),11,dim())];
            NSSlider*gain=trackSlider(s.gainDB,-60,6,self,@selector(rowMixSlider:));gain.frame=NSMakeRect(xGain,7,gainW,22);gain.tag=i*10+1;gain.toolTip=@"Volume traccia";[card addSubview:gain];
            NSTextField*gainLabel=label(@"",NSMakeRect(xGain+3,31,gainW-6,17),11,ink(),NSFontWeightMedium);gainLabel.identifier=@"gainValue";[card addSubview:gainLabel];
            NSSlider*pan=trackSlider(s.pan,-1,1,self,@selector(rowMixSlider:));pan.frame=NSMakeRect(xPan,7,panW,22);pan.tag=i*10+2;pan.toolTip=@"Panoramica";[card addSubview:pan];
            NSTextField*panLabel=label(@"C",NSMakeRect(xPan+3,31,panW-6,17),11,dim());panLabel.identifier=@"panValue";[card addSubview:panLabel];
            CiapoMeter*meter=[[CiapoMeter alloc]initWithFrame:NSMakeRect(xMeter,17,std::max<CGFloat>(25,meterW),22)];meter.identifier=@"meter";[card addSubview:meter];
            NSButton*fx=btn(@"FX ＋",NSMakeRect(xFX,30,107,21),self,@selector(rowFX:));fx.identifier=@"fxButton";fx.tag=i;fx.bordered=NO;fx.contentTintColor=dim();fx.toolTip=@"Gestisci effetti";[card addSubview:fx];
            NSButton*m=[NSButton buttonWithTitle:@"M" target:self action:@selector(rowMixToggle:)];[m setButtonType:NSButtonTypePushOnPushOff];m.tag=i*10+1;m.identifier=@"muteToggle";m.bordered=NO;m.toolTip=@"Mute";m.frame=NSMakeRect(xFX+15,6,36,21);[card addSubview:m];
            NSButton*so=[NSButton buttonWithTitle:@"S" target:self action:@selector(rowMixToggle:)];[so setButtonType:NSButtonTypePushOnPushOff];so.tag=i*10+2;so.identifier=@"soloToggle";so.bordered=NO;so.toolTip=@"Solo";so.frame=NSMakeRect(xFX+57,6,36,21);[card addSubview:so];j++;
        }
        self.mixerScroll.documentView=doc;[self.mixerScroll.contentView scrollToPoint:NSMakePoint(0,std::clamp<CGFloat>(previousY,0,std::max<CGFloat>(0,NSHeight(doc.frame)-self.mixerScroll.contentSize.height)))];[self.mixerScroll reflectScrolledClipView:self.mixerScroll.contentView];
    }
    for(size_t i:visibleTracks)[self refreshChannelControls:i skip:nil];[self refreshMixerMaster];
}
- (void)mixerMaster:(NSSlider*)sender{if(busy){[self refreshMixerMaster];return;}self.master.doubleValue=sender.doubleValue;[self masterChanged:nil];}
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

