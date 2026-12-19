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
- (void)wirePianoCanvas:(Canvas*)cv{
    __weak Studio*ws=self;
    cv.editPianoNote=^BOOL(NSInteger i,NSInteger n,Tick start,Tick length,int pitch,int velocity,int channel,BOOL remove){
        return [ws editPianoTrack:i note:n start:start duration:length pitch:pitch velocity:velocity channel:channel remove:remove];
    };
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
    NSInteger j=self.pianoGridStep==1?0:self.pianoGridStep==.5?1:self.pianoGridStep==.25?2:self.pianoGridStep==.125?3:4;
    [self.mainGridMenu selectItemAtIndex:j];[self.editorGridMenu selectItemAtIndex:j];
}
