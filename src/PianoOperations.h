// The piano roll edits the same MIDI model and plays the exact Audio Unit
// belonging to the selected track. No separate preview synthesizer.
- (void)stopPianoPreview {
    AVAudioUnit*u=self.previewInstrument;if(u){sendPianoMIDI(u,self.previewPitch,self.previewChannel,0,NO);self.previewInstrument=nil;}
}
- (void)previewTrack:(NSInteger)i pitch:(int)p channel:(int)c velocity:(int)v on:(BOOL)on{
    if(!on){[self stopPianoPreview];return;}[self stopPianoPreview];
    if(!loaded||busy||i<0||i>=(NSInteger)working.tracks.size()||self.clips[@(i)])return;
    ChannelStrip*s=self.strips[@(i)];AVAudioUnit*u=s.instrument;
    if(!u||![self.engine.attachedNodes containsObject:u]){[self message:@"Seleziona uno strumento AU per ascoltare la nota"];return;}
    NSError*error=nil;
    if(!self.engine.isRunning){if(![self.engine startAndReturnError:&error]){[self message:error.localizedDescription?:@"Impossibile avviare l'audio"];return;}[self applyAllEffects];[self applyMix];}
    int channel=ciapo::edit::soundingChannel(working.tracks[i],c);
    if(sendPianoMIDI(u,p,channel,v,YES)){self.previewInstrument=u;self.previewPitch=p;self.previewChannel=channel;}
    else [self message:@"Lo strumento non ha accettato il messaggio MIDI di anteprima"];
}
- (BOOL)editPianoTrack:(NSInteger)i note:(NSInteger)index start:(Tick)start duration:(Tick)duration pitch:(int)p velocity:(int)v channel:(int)c remove:(BOOL)remove {
    if(!loaded||busy||i<0||i>=(NSInteger)working.tracks.size()||self.clips[@(i)])return NO;
    try{
        Track next=working.tracks[i];auto notes=next.notes();if(index>=0&&index>=(NSInteger)notes.size())return NO;
        if(remove&&index<0)return NO;
        ciapo::edit::changeNote(next,index<0?notes.size():(size_t)index,start,duration,p,v,c,remove);
        BOOL resume=transportRunning;
        [self stopPianoPreview];[self pause];[self rememberEdit];working.tracks[i]=std::move(next);self.notation.selectedPitch=-1;
        [self finishRegionChange:remove?@"Nota MIDI eliminata · ⌘Z annulla":index<0?@"Nota MIDI inserita · ⌘Z annulla":@"Nota MIDI aggiornata · ⌘Z annulla"];
        if(resume&&sequenceValid&&cursor<(double)working.end()/working.ppq)[self startPlayback];
        return YES;
    }catch(const std::exception&e){[self message:ns(e.what())];return NO;}
}
- (BOOL)editPianoTrack:(NSInteger)i indices:(const std::vector<size_t>&)indices replacing:(const std::vector<Note>&)notes {
    if(!loaded||busy||i<0||i>=(NSInteger)working.tracks.size()||self.clips[@(i)]||(indices.empty()&&notes.empty()))return NO;
    try{Track next=working.tracks[i];ciapo::edit::replaceNotes(next,indices,notes);BOOL resume=transportRunning;[self stopPianoPreview];[self pause];[self rememberEdit];working.tracks[i]=std::move(next);self.notation.selectedPitch=-1;
        [self finishRegionChange:[NSString stringWithFormat:@"%lu note aggiornate · ⌘Z annulla",(unsigned long)std::max(indices.size(),notes.size())]];if(resume&&sequenceValid&&cursor<(double)working.end()/working.ppq)[self startPlayback];return YES;
    }catch(const std::exception&e){[self message:ns(e.what())];return NO;}
}
- (BOOL)copyPianoSelection{
    Canvas*cv=self.canvas;auto indices=[cv selectedPianoIndices];if(indices.empty()){[self message:@"Seleziona le note da copiare nel Piano roll"];return NO;}auto notes=working.tracks[cv.track].notes();Tick first=0xfffffff;for(auto i:indices)first=std::min(first,notes[i].start);pianoClipboard.clear();
    for(auto i:indices){auto n=notes[i];n.start-=first;n.end-=first;n.on=n.off=SIZE_MAX;pianoClipboard.push_back(n);}pianoClipboardPPQ=working.ppq;[self message:[NSString stringWithFormat:@"%lu note copiate · incolla al cursore",(unsigned long)pianoClipboard.size()]];return YES;
}
- (BOOL)pastePianoAt:(Tick)at{
    if(![self.canvas isPiano]||pianoClipboard.empty()){[self message:@"Copia prima una o più note MIDI"];return NO;}auto notes=pianoClipboard;double ratio=(double)working.ppq/std::max(1,pianoClipboardPPQ);for(auto&n:notes){Tick len=std::max<Tick>(1,llround((n.end-n.start)*ratio));n.start=at+llround(n.start*ratio);n.end=n.start+len;}return [self.canvas applyPianoNotes:std::vector<size_t>{} replacing:notes];
}
- (void)duplicatePianoSelection:(id)sender{(void)sender;auto indices=[self.canvas selectedPianoIndices];if(indices.empty())return;auto notes=working.tracks[self.canvas.track].notes();Tick end=0;for(auto i:indices)end=std::max(end,notes[i].end);if([self copyPianoSelection])[self pastePianoAt:end];}
- (void)selectAllPiano:(id)sender{(void)sender;[self.canvas selectAllPianoNotes];}
- (NSMenu*)pianoContextMenu{
    NSMenu*m=[NSMenu new];BOOL selected=[self.canvas hasSelectedPianoNote];m.autoenablesItems=NO;
    auto add=[&](NSString*t,SEL action,BOOL enabled){NSMenuItem*i=[m addItemWithTitle:t action:action keyEquivalent:@""];i.target=self;i.enabled=enabled;};
    add(@"Modifica nota…",@selector(pianoNoteDialog:),([self.canvas selectedPianoIndices]).size()==1);add(@"Velocity…",@selector(pianoVelocityDialog:),selected);add(@"Quantizza…",@selector(pianoQuantizeDialog:),YES);[m addItem:[NSMenuItem separatorItem]];
    add(@"Seleziona tutte le note",@selector(selectAllPiano:),YES);add(@"Taglia note",@selector(cutRegion:),selected);add(@"Copia note",@selector(copyRegion:),selected);add(@"Incolla note al cursore",@selector(pasteRegion:),!pianoClipboard.empty());add(@"Duplica note",@selector(duplicateRegion:),selected);add(@"Dividi note al cursore",@selector(splitRegion:),selected);add(@"Elimina note",@selector(deleteRegion:),selected);add(@"Deseleziona",@selector(clearRegionSelection:),selected);return m;
}
- (void)pianoVelocityDialog:(id)sender{
    (void)sender;if(![self.canvas isPiano]||busy)return;auto indices=[self.canvas selectedPianoIndices];if(indices.empty()){[self message:@"Seleziona una o più note per modificarne la velocity"];return;}
    auto notes=working.tracks[self.canvas.track].notes();int lo=127,hi=1;for(auto i:indices){lo=std::min(lo,notes[i].velocity);hi=std::max(hi,notes[i].velocity);}NSAlert*a=[NSAlert new];a.messageText=@"Dinamica MIDI · Velocity";a.informativeText=[NSString stringWithFormat:@"%lu note selezionate · valori attuali %d–%d. Le modifiche relative conservano le differenze dinamiche del pianista, salvo il limite 1–127.",(unsigned long)indices.size(),lo,hi];
    NSView*v=[[NSView alloc]initWithFrame:NSMakeRect(0,0,320,58)];NSPopUpButton*mode=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(0,30,320,26) pullsDown:NO];[mode addItemsWithTitles:@[@"Variazione relativa (± velocity)",@"Imposta valore assoluto (1–127)",@"Scala della dinamica (%)"]];[v addSubview:mode];NSTextField*f=[[NSTextField alloc]initWithFrame:NSMakeRect(0,0,320,25)];f.stringValue=@"0";[v addSubview:f];a.accessoryView=v;[a addButtonWithTitle:@"Applica"];[a addButtonWithTitle:@"Annulla"];if([a runModal]!=NSAlertFirstButtonReturn)return;
    double n=0;NSScanner*scan=[NSScanner scannerWithString:[f.stringValue stringByReplacingOccurrencesOfString:@"," withString:@"."]];if(![scan scanDouble:&n]||!scan.isAtEnd||!std::isfinite(n)||(mode.indexOfSelectedItem==0&&(n<-126||n>126))||(mode.indexOfSelectedItem==1&&(n<1||n>127))||(mode.indexOfSelectedItem==2&&(n<1||n>400))){[self message:@"Valore velocity non valido"];return;}
    std::vector<Note> result;for(auto i:indices){auto note=notes[i];double value=mode.indexOfSelectedItem==0?note.velocity+n:mode.indexOfSelectedItem==1?n:note.velocity*n/100.;note.velocity=std::clamp((int)llround(value),1,127);result.push_back(note);}[self.canvas applyPianoNotes:indices replacing:result];
}
- (void)pianoNoteDialog:(id)sender{
    (void)sender;auto indices=[self.canvas selectedPianoIndices];if(indices.size()!=1||busy){[self message:@"Seleziona una singola nota per l’editor numerico"];return;}auto note=working.tracks[self.canvas.track].notes()[indices[0]];NSAlert*a=[NSAlert new];a.messageText=@"Modifica nota MIDI";a.informativeText=@"Posizione: beat a partire da 1. Durata in quarti. Velocity: 1–127.";
    NSView*v=[[NSView alloc]initWithFrame:NSMakeRect(0,0,310,116)];NSArray*titles=@[@"Altezza MIDI (0–127)",@"Posizione (beat)",@"Durata (quarti)",@"Velocity (dinamica)"];NSArray*values=@[@(note.pitch),@((double)note.start/working.ppq+1),@((double)(note.end-note.start)/working.ppq),@(note.velocity)];NSMutableArray<NSTextField*>*fields=[NSMutableArray array];for(NSUInteger j=0;j<4;j++){CGFloat y=87-j*29;[v addSubview:label(titles[j],NSMakeRect(0,y+3,175,20),12,NSColor.labelColor)];NSTextField*f=[[NSTextField alloc]initWithFrame:NSMakeRect(177,y,130,25)];f.stringValue=j==0||j==3?[values[j] stringValue]:[NSString stringWithFormat:@"%.5f",[values[j] doubleValue]];[v addSubview:f];[fields addObject:f];}a.accessoryView=v;[a addButtonWithTitle:@"Applica"];[a addButtonWithTitle:@"Annulla"];if([a runModal]!=NSAlertFirstButtonReturn)return;
    double data[4]={};for(NSUInteger j=0;j<4;j++){NSScanner*scan=[NSScanner scannerWithString:[fields[j].stringValue stringByReplacingOccurrencesOfString:@"," withString:@"."]];if(![scan scanDouble:&data[j]]||!scan.isAtEnd||!std::isfinite(data[j])){[self message:@"Valori nota non validi"];return;}}if(data[0]<0||data[0]>127||data[1]<1||data[2]<=0||data[1]+data[2]>0xfffffff/(double)working.ppq||data[3]<1||data[3]>127){[self message:@"Valori nota fuori gamma"];return;}note.pitch=llround(data[0]);note.start=llround((data[1]-1)*working.ppq);note.end=note.start+std::max<Tick>(1,llround(data[2]*working.ppq));note.velocity=llround(data[3]);[self.canvas applyPianoNotes:indices replacing:std::vector<Note>{note}];
}
- (void)pianoQuantizeDialog:(id)sender{
    (void)sender;if(![self.canvas isPiano]||busy)return;auto selected=[self.canvas selectedPianoIndices];NSAlert*a=[NSAlert new];a.messageText=@"Quantizzazione MIDI";a.informativeText=@"Sposta l’inizio delle note verso la griglia. Intensità 100% = perfettamente in griglia, 50% = mantieni parte dell’espressione. La velocity resta invariata. Le durate restano originali se non richiesto diversamente.";
    NSView*v=[[NSView alloc]initWithFrame:NSMakeRect(0,0,370,180)];NSPopUpButton*scope=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(137,151,232,26) pullsDown:NO];[scope addItemsWithTitles:@[@"Note selezionate",@"Intera traccia MIDI"]];[scope selectItemAtIndex:selected.empty()?1:0];if(selected.empty())[[scope itemAtIndex:0]setEnabled:NO];[v addSubview:label(@"Applica a",NSMakeRect(0,153,132,22),12,NSColor.labelColor)];[v addSubview:scope];
    NSPopUpButton*grid=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(137,122,232,26) pullsDown:NO];[grid addItemsWithTitles:@[@"1/4 · quarto",@"1/8 · ottavo",@"1/16 · sedicesimo",@"1/32 · trentaduesimo",@"1/4 · terzina",@"1/8 · terzina",@"1/16 · terzina",@"1/32 · terzina"]];[grid selectItemAtIndex:2];[v addSubview:label(@"Griglia",NSMakeRect(0,124,132,22),12,NSColor.labelColor)];[v addSubview:grid];
    NSTextField*strength=[[NSTextField alloc]initWithFrame:NSMakeRect(137,93,82,25)];strength.stringValue=@"100";[v addSubview:label(@"Intensità (%)",NSMakeRect(0,96,132,20),12,NSColor.labelColor)];[v addSubview:strength];
    NSTextField*swing=[[NSTextField alloc]initWithFrame:NSMakeRect(137,64,82,25)];swing.stringValue=@"50";[v addSubview:label(@"Swing (50–75%)",NSMakeRect(0,67,132,20),12,NSColor.labelColor)];[v addSubview:swing];
    NSButton*duration=[NSButton checkboxWithTitle:@"Quantizza anche la durata" target:nil action:NULL];duration.frame=NSMakeRect(0,31,365,23);[v addSubview:duration];NSButton*overlap=[NSButton checkboxWithTitle:@"Accorcia le note selezionate se si sovrappongono" target:nil action:NULL];overlap.frame=NSMakeRect(0,3,370,23);overlap.state=NSControlStateValueOn;[v addSubview:overlap];a.accessoryView=v;[a addButtonWithTitle:@"Quantizza"];[a addButtonWithTitle:@"Annulla"];if([a runModal]!=NSAlertFirstButtonReturn)return;
    double st=0,sw=0;NSScanner*ss=[NSScanner scannerWithString:strength.stringValue],*sc=[NSScanner scannerWithString:swing.stringValue];if(![ss scanDouble:&st]||!ss.isAtEnd||!std::isfinite(st)||st<0||st>100||![sc scanDouble:&sw]||!sc.isAtEnd||!std::isfinite(sw)||sw<50||sw>75){[self message:@"Intensità 0–100 e swing 50–75"];return;}if(st==0){[self message:@"Intensità zero · nessuna modifica"];return;}
    auto all=working.tracks[self.canvas.track].notes();if(scope.indexOfSelectedItem==1){selected.clear();for(size_t i=0;i<all.size();i++)selected.push_back(i);}if(selected.empty())return;
    static const double grids[]={1,.5,.25,.125,2./3.,1./3.,1./6.,1./12.};NSInteger j=std::clamp<NSInteger>(grid.indexOfSelectedItem,0,7);try{auto result=ciapo::edit::quantizedNotes(all,selected,working.ppq,grids[j],st/100.,j>=4?.5:sw/100.,duration.state==NSControlStateValueOn,overlap.state==NSControlStateValueOn);if([self.canvas applyPianoNotes:selected replacing:result])[self message:@"Quantizzazione applicata · velocity originale conservata · ⌘Z annulla"];}catch(const std::exception&e){[self message:ns(e.what())];}
}
- (void)wirePianoCanvas:(Canvas*)cv{
    __weak Studio*ws=self;
    cv.editPianoNote=^BOOL(NSInteger i,NSInteger n,Tick start,Tick length,int pitch,int velocity,int channel,BOOL remove){
        return [ws editPianoTrack:i note:n start:start duration:length pitch:pitch velocity:velocity channel:channel remove:remove];
    };
    cv.editPianoNotes=^BOOL(NSInteger i,const std::vector<size_t>&indices,const std::vector<Note>&notes){return [ws editPianoTrack:i indices:indices replacing:notes];};
    cv.pianoMenu=^NSMenu*{return [ws pianoContextMenu];};
    cv.auditionNote=^(NSInteger i,int p,int c,int v,BOOL on){[ws previewTrack:i pitch:p channel:c velocity:v on:on];};
    cv.pianoGrid=self.pianoGridStep;
}
- (NSPopUpButton*)pianoGridMenuAt:(NSRect)f{
    NSPopUpButton*p=[[NSPopUpButton alloc]initWithFrame:f pullsDown:NO];
    [p addItemsWithTitles:@[@"Griglia 1/4",@"Griglia 1/8",@"Griglia 1/16",@"Griglia 1/32",@"Griglia libera"]];
    p.target=self;p.action=@selector(setPianoGrid:);p.toolTip=@"Aggancio temporale · tieni premuto ⌥ per spostare liberamente";
    return p;
}
- (void)setPianoGrid:(NSPopUpButton*)sender{
    static const double values[]={1,.5,.25,.125,0};
    NSInteger j=std::clamp<NSInteger>(sender.indexOfSelectedItem,0,4);self.pianoGridStep=values[j];
    self.mainCanvas.pianoGrid=self.pianoGridStep;self.editorCanvas.pianoGrid=self.pianoGridStep;
    [self.mainGridMenu selectItemAtIndex:j];[self.editorGridMenu selectItemAtIndex:j];[self.canvas setNeedsDisplay:YES];
}
- (void)syncPianoTools{
    BOOL piano=[self.canvas isPiano];NSSegmentedControl*control=self.editorWindow?self.editorToolControl:self.toolControl;
    [control setEnabled:piano forSegment:1];
    if(!piano&&control.selectedSegment==1)control.selectedSegment=0;
    self.canvas.pencil=piano&&control.selectedSegment==1;self.canvas.scissors=control.selectedSegment==2;
    self.mainGridMenu.hidden=viewMode!=1||self.clips[@([self selectedTrack])]!=nil;
    if(self.editorGridMenu)self.editorGridMenu.hidden=!piano;
    self.mainQuantizeButton.hidden=viewMode!=1||!piano;self.mainVelocityButton.hidden=viewMode!=1||!piano;self.rangeLabel.hidden=viewMode==1&&piano;
    self.editorQuantizeButton.hidden=!piano;self.editorVelocityButton.hidden=!piano;self.editorRangeLabel.hidden=piano;
    NSInteger j=self.pianoGridStep==1?0:self.pianoGridStep==.5?1:self.pianoGridStep==.25?2:self.pianoGridStep==.125?3:4;
    [self.mainGridMenu selectItemAtIndex:j];[self.editorGridMenu selectItemAtIndex:j];
}

