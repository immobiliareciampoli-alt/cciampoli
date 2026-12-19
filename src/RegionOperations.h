- (void)updateRangeLabel{
    if(!self.rangeLabel)return;if([self.canvas hasRange]){double a=std::min(self.canvas.selectionStart,self.canvas.selectionEnd),b=std::max(self.canvas.selectionStart,self.canvas.selectionEnd);self.rangeLabel.stringValue=[NSString stringWithFormat:@"Beat %.2f – %.2f  ·  %.2f quarti",a+1,b+1,b-a];}else self.rangeLabel.stringValue=[self.canvas isPiano]?@"Doppio clic: nota · ⌥: libera":@"Trascina audio · ⇧ trascina: seleziona";if(self.editorRangeLabel)self.editorRangeLabel.stringValue=self.rangeLabel.stringValue;
}
- (void)selectRegionTool:(NSSegmentedControl*)sender{[self.canvas cancelPianoInteraction];self.canvas.pencil=sender.selectedSegment==1&&[self.canvas isPiano];self.canvas.scissors=sender.selectedSegment==2;[self message:self.canvas.scissors?@"Forbici attive · clic su una regione per dividerla":self.canvas.pencil?@"Matita · clic per inserire una nota, trascina per definirne la durata":[self.canvas isPiano]?@"Doppio clic su uno spazio vuoto per creare una nota; trascina la nota o il suo bordo · ⌥ libero · Shift seleziona intervallo":@"Trascina un audio per spostarlo · Shift+trascina per selezionare un intervallo"];}
- (void)zoomIn:(id)sender{(void)sender;[self.canvas zoomBy:1.55 anchor:cursor];}
- (void)zoomOut:(id)sender{(void)sender;[self.canvas zoomBy:1/1.55 anchor:cursor];}
- (void)zoomFit:(id)sender{(void)sender;[self.canvas fitTimeline];}
- (void)zoomRowUp:(id)sender{(void)sender;[self.canvas resizeSelected:40];}
- (void)zoomRowDown:(id)sender{(void)sender;[self.canvas resizeSelected:-40];}
- (void)clearRegionSelection:(id)sender{(void)sender;[self.canvas clearRange];}
- (BOOL)regionBounds:(double*)a end:(double*)b index:(NSInteger*)idx {
    if(!loaded||busy||viewMode>=2){[self message:@"Passa ad Arrangia o Piano roll per modificare una regione"];return NO;}
    NSInteger i=[self selectedTrack];if(i<0){[self message:@"Seleziona una traccia"];return NO;}if(![self.canvas hasRange]||self.canvas.selectionTrack!=i){[self message:@"Trascina sulla traccia per evidenziare un intervallo"];return NO;}
    *a=std::min(self.canvas.selectionStart,self.canvas.selectionEnd);*b=std::max(self.canvas.selectionStart,self.canvas.selectionEnd);*idx=i;return YES;
}
- (void)finishRegionChange:(NSString*)msg {
    [self updateAudioEnds];[self rebuildSequence];[self reloadTrackRows];[self.canvas resizeRows];[self updateRangeLabel];[self message:msg];
}
- (void)splitAtBeat:(double)b{
    if(!loaded||busy||[self selectedTrack]<0)return;NSInteger i=[self selectedTrack];[self pause];try{AudioClip*c=self.clips[@(i)];BOOL changed=NO;if(c){auto r=c->regions;changed=ciapo::region::splitAudio(r,TempoClock(working).seconds(b),c.file.processingFormat.sampleRate);if(changed){[self rememberEdit];c->regions=std::move(r);}}
        else{Track t=working.tracks[i];changed=ciapo::region::split(t,llround(b*working.ppq));if(changed){[self rememberEdit];working.tracks[i]=std::move(t);}}
        if(changed)[self finishRegionChange:@"Regione divisa · doppio clic per selezionarne una parte"];else [self message:@"Il punto è fuori dalla regione o già diviso"];
    }catch(const std::exception&e){[self message:ns(e.what())];}
}
- (void)splitRegion:(id)sender{
    (void)sender;if(!loaded||busy||viewMode>=2||[self selectedTrack]<0)return;NSInteger i=[self selectedTrack];if(![self.canvas hasRange]||self.canvas.selectionTrack!=i){[self splitAtBeat:cursor];return;}
    [self pause];double a=std::min(self.canvas.selectionStart,self.canvas.selectionEnd),b=std::max(self.canvas.selectionStart,self.canvas.selectionEnd);try{AudioClip*c=self.clips[@(i)];BOOL changed=NO;if(c){auto r=c->regions;TempoClock clock(working);changed=ciapo::region::splitAudio(r,clock.seconds(a),c.file.processingFormat.sampleRate);changed=ciapo::region::splitAudio(r,clock.seconds(b),c.file.processingFormat.sampleRate)||changed;if(changed){[self rememberEdit];c->regions=std::move(r);}}
        else{Track t=working.tracks[i];changed=ciapo::region::split(t,llround(a*working.ppq));changed=ciapo::region::split(t,llround(b*working.ppq))||changed;if(changed){[self rememberEdit];working.tracks[i]=std::move(t);}}
        if(changed)[self finishRegionChange:@"Regione separata ai due bordi della selezione"];else [self message:@"Nessun nuovo punto di divisione"];
    }catch(const std::exception&e){[self message:ns(e.what())];}
}
- (BOOL)storeRegionFrom:(double)a to:(double)b index:(NSInteger)i {
    try{AudioClip*c=self.clips[@(i)];if(c){TempoClock clock(working);double x=clock.seconds(a),z=clock.seconds(b);auto buf=ciapo::region::copyAudio(c->regions,x,z,c.file.processingFormat.sampleRate);if(buf.empty()){[self message:@"La selezione non contiene audio"];return NO;}audioClipboard=std::move(buf);audioClipboardLength=z-x;clipboardKind=2;clipboardTrack=i;}
        else{auto buf=ciapo::region::copyMidi(working.tracks[i],llround(a*working.ppq),llround(b*working.ppq));if(buf.notes.empty()){[self message:@"La selezione non contiene note MIDI"];return NO;}midiClipboard=std::move(buf);clipboardKind=1;clipboardTrack=i;}return YES;
    }catch(const std::exception&e){[self message:ns(e.what())];return NO;}
}
- (void)copyRegion:(id)sender{(void)sender;double a,b;NSInteger i;if([self regionBounds:&a end:&b index:&i]&&[self storeRegionFrom:a to:b index:i])[self message:@"Intervallo copiato · posiziona il cursore e usa Incolla"];}
- (void)deleteRangeFrom:(double)a to:(double)b index:(NSInteger)i {
    [self pause];try{AudioClip*c=self.clips[@(i)];if(c){TempoClock clock(working);auto r=ciapo::region::eraseAudio(c->regions,clock.seconds(a),clock.seconds(b),c.file.processingFormat.sampleRate);ciapo::region::validate(r,c.file.length,c.file.processingFormat.sampleRate);[self rememberEdit];c->regions=std::move(r);}
        else{auto t=ciapo::region::eraseMidi(working.tracks[i],llround(a*working.ppq),llround(b*working.ppq));[self rememberEdit];working.tracks[i]=std::move(t);}
        [self.canvas clearRange];[self finishRegionChange:@"Intervallo rimosso · il resto della traccia rimane nella posizione originale · ⌘Z annulla"];
    }catch(const std::exception&e){[self message:ns(e.what())];}
}
- (void)cutRegion:(id)sender{(void)sender;double a,b;NSInteger i;if([self regionBounds:&a end:&b index:&i]&&[self storeRegionFrom:a to:b index:i])[self deleteRangeFrom:a to:b index:i];}
- (void)deleteRegion:(id)sender{(void)sender;if([self.canvas hasSelectedPianoNote]){[self.canvas deleteSelectedPianoNote];return;}double a,b;NSInteger i;if([self regionBounds:&a end:&b index:&i])[self deleteRangeFrom:a to:b index:i];}
- (BOOL)confirmOverwrite:(BOOL)overlap {
    if(!overlap)return YES;NSAlert*a=[NSAlert new];a.messageText=@"Sostituire il contenuto nella destinazione?";a.informativeText=@"L'incolla sostituisce le note o l'audio nell'intervallo occupato. Non sposta il resto della traccia. Puoi annullare con ⌘Z.";[a addButtonWithTitle:@"Sostituisci"];[a addButtonWithTitle:@"Annulla"];return [a runModal]==NSAlertFirstButtonReturn;
}
- (void)pasteAt:(double)at index:(NSInteger)i {
    if(!loaded||busy||i<0||viewMode>=2||!clipboardKind){[self message:@"Copia o taglia prima una regione"];return;}[self pause];try{AudioClip*c=self.clips[@(i)];double end=at;
        if(c){if(clipboardKind!=2||clipboardTrack!=i){[self message:@"Per ora le regioni audio si incollano sulla stessa traccia sorgente"];return;}TempoClock clock(working);double dest=clock.seconds(at),rate=c.file.processingFormat.sampleRate;auto existing=ciapo::region::copyAudio(c->regions,dest,dest+audioClipboardLength,rate);if(![self confirmOverwrite:!existing.empty()])return;auto r=ciapo::region::pasteAudio(c->regions,audioClipboard,audioClipboardLength,dest,rate,c.file.length);[self rememberEdit];c->regions=std::move(r);end=clock.beat(dest+audioClipboardLength);}
        else{if(clipboardKind!=1){[self message:@"Seleziona una traccia MIDI per incollare note MIDI"];return;}Tick tick=llround(at*working.ppq);auto existing=ciapo::region::copyMidi(working.tracks[i],tick,tick+midiClipboard.length);if(![self confirmOverwrite:!existing.notes.empty()])return;auto t=ciapo::region::pasteMidi(working.tracks[i],midiClipboard,tick);[self rememberEdit];working.tracks[i]=std::move(t);end=at+(double)midiClipboard.length/working.ppq;}
        self.canvas.selectionTrack=i;self.canvas.selectionStart=at;self.canvas.selectionEnd=end;[self finishRegionChange:@"Regione incollata · ⌘Z annulla"];
    }catch(const std::exception&e){[self message:ns(e.what())];}
}
- (void)pasteRegion:(id)sender{(void)sender;[self pasteAt:cursor index:[self selectedTrack]];}
- (void)duplicateRegion:(id)sender{(void)sender;double a,b;NSInteger i;if([self regionBounds:&a end:&b index:&i]&&[self storeRegionFrom:a to:b index:i])[self pasteAt:b index:i];}
- (void)trimRegion:(id)sender{
    (void)sender;double a,b;NSInteger i;if(![self regionBounds:&a end:&b index:&i])return;NSAlert*w=[NSAlert new];w.messageText=@"Mantieni soltanto la selezione?";w.informativeText=@"Rimuove le note o le regioni audio esterne all'intervallo selezionato, senza riposizionare la selezione. Puoi annullare.";[w addButtonWithTitle:@"Ritaglia"];[w addButtonWithTitle:@"Annulla"];if([w runModal]!=NSAlertFirstButtonReturn)return;
    [self pause];try{AudioClip*c=self.clips[@(i)];if(c){TempoClock clock(working);double x=clock.seconds(a),z=clock.seconds(b);auto r=ciapo::region::copyAudio(c->regions,x,z,c.file.processingFormat.sampleRate);for(auto&v:r)v.at+=x;ciapo::region::validate(r,c.file.length,c.file.processingFormat.sampleRate);[self rememberEdit];c->regions=std::move(r);}else{auto t=working.tracks[i];Tick x=llround(a*working.ppq),z=llround(b*working.ppq);if(x>0)t=ciapo::region::eraseMidi(std::move(t),0,x);Tick end=ciapo::region::trackEnd(t);if(end>z)t=ciapo::region::eraseMidi(std::move(t),z,end);[self rememberEdit];working.tracks[i]=std::move(t);}[self finishRegionChange:@"Ritaglio effettuato · ⌘Z annulla"];}catch(const std::exception&e){[self message:ns(e.what())];}
}
- (void)moveRegion:(id)sender{
    (void)sender;double a,b;NSInteger i;if(![self regionBounds:&a end:&b index:&i])return;NSAlert*w=[NSAlert new];w.messageText=@"Sposta la selezione";w.informativeText=@"Inserisci il nuovo beat di inizio (il brano comincia dal beat 1). La durata dell'audio in secondi rimane invariata.";NSTextField*f=[[NSTextField alloc]initWithFrame:NSMakeRect(0,0,320,26)];f.stringValue=[NSString stringWithFormat:@"%.2f",a+1];w.accessoryView=f;[w addButtonWithTitle:@"Sposta"];[w addButtonWithTitle:@"Annulla"];if([w runModal]!=NSAlertFirstButtonReturn)return;
    NSScanner*s=[NSScanner scannerWithString:[f.stringValue stringByReplacingOccurrencesOfString:@"," withString:@"."]];double d;if(![s scanDouble:&d]||!s.isAtEnd||!std::isfinite(d)||d<1||d>100000){[self message:@"Posizione non valida"];return;}d-=1;if(fabs(d-a)<1e-6)return;[self pause];try{AudioClip*c=self.clips[@(i)];double end;
        if(c){TempoClock clock(working);double x=clock.seconds(a),z=clock.seconds(b),dest=clock.seconds(d),rate=c.file.processingFormat.sampleRate;auto slice=ciapo::region::copyAudio(c->regions,x,z,rate);if(slice.empty())return;auto trimmed=ciapo::region::eraseAudio(c->regions,x,z,rate);if(![self confirmOverwrite:!ciapo::region::copyAudio(trimmed,dest,dest+z-x,rate).empty()])return;auto next=ciapo::region::pasteAudio(trimmed,slice,z-x,dest,rate,c.file.length);[self rememberEdit];c->regions=std::move(next);end=clock.beat(dest+z-x);}
        else{Tick x=llround(a*working.ppq),z=llround(b*working.ppq),dest=llround(d*working.ppq);auto slice=ciapo::region::copyMidi(working.tracks[i],x,z);if(slice.notes.empty())return;auto trimmed=ciapo::region::eraseMidi(working.tracks[i],x,z);if(![self confirmOverwrite:!ciapo::region::copyMidi(trimmed,dest,dest+slice.length).notes.empty()])return;auto next=ciapo::region::pasteMidi(trimmed,slice,dest);[self rememberEdit];working.tracks[i]=std::move(next);end=d+(double)slice.length/working.ppq;}
        self.canvas.selectionTrack=i;self.canvas.selectionStart=d;self.canvas.selectionEnd=end;[self finishRegionChange:@"Regione spostata · ⌘Z annulla"];
    }catch(const std::exception&e){[self message:ns(e.what())];}
}
- (void)renameTrack:(id)sender{
    (void)sender;NSInteger i=[self selectedTrack];if(i<0||busy)return;NSAlert*a=[NSAlert new];a.messageText=@"Rinomina traccia";NSTextField*f=[[NSTextField alloc]initWithFrame:NSMakeRect(0,0,340,26)];f.stringValue=trackName(working,i);a.accessoryView=f;[a addButtonWithTitle:@"Rinomina"];[a addButtonWithTitle:@"Annulla"];if([a runModal]!=NSAlertFirstButtonReturn||!f.stringValue.length)return;
    [self pause];[self rememberEdit];std::string name=f.stringValue.UTF8String;auto&tr=working.tracks[i];tr.events.erase(std::remove_if(tr.events.begin(),tr.events.end(),[](auto&e){return e.status==0xff&&e.type==3;}),tr.events.end());tr.events.push_back({0,0xff,3,Bytes(name.begin(),name.end())});ciapo::edit::sortEvents(tr);[self finishRegionChange:@"Traccia rinominata"];
}
- (void)toggleTrackMute:(id)sender{(void)sender;NSInteger i=[self selectedTrack];if(i>=0&&!busy){working.tracks[i].muted=!working.tracks[i].muted;[self applyMix];[self syncInspector];}}
- (void)toggleTrackSolo:(id)sender{(void)sender;ChannelStrip*s=[self selectedStrip];if(s&&!busy){s.solo=!s.solo;[self applyMix];[self syncInspector];}}
- (void)removeMidiTrack:(id)sender{
    (void)sender;NSInteger idx=[self selectedTrack];if(idx<0||busy||self.clips[@(idx)])return;NSAlert*a=[NSAlert new];a.messageText=@"Rimuovere la traccia MIDI?";a.informativeText=@"Rimuove il canale dal progetto, non il file MIDI sorgente.";[a addButtonWithTitle:@"Rimuovi"];[a addButtonWithTitle:@"Annulla"];if([a runModal]!=NSAlertFirstButtonReturn)return;
    [self removeMixerTaps];[self pause];[self.engine stop];self.sequence=nil;sequenceValid=NO;[self closeEditors];ChannelStrip*s=self.strips[@(idx)];for(AVAudioUnit*u in s.fx)if([self.engine.attachedNodes containsObject:u])[self.engine detachNode:u];for(id n in @[(id)s.instrument?:[NSNull null],(id)s.eq,(id)s.compressor?:[NSNull null],(id)s.insert?:[NSNull null],(id)s.fader,(id)s.mixer])if([n isKindOfClass:[AVAudioNode class]]&&[self.engine.attachedNodes containsObject:n])[self.engine detachNode:n];[self.strips removeObjectForKey:@(idx)];[self.trackIcons removeObjectForKey:@(idx)];
    working.tracks[idx].events.clear();original.tracks[idx].events.clear();if(visibleTracks.size()==1){Track t;t.events={{0,0xff,3,{'P','i','a','n','o'}},{0,0xb0,0,{123,0}}};working.tracks[idx]=t;original.tracks[idx]=t;}editUndo.clear();audioUndo.clear();[self.undoChords removeAllObjects];[self.undoMedia removeAllObjects];[self.undoLyrics removeAllObjects];[self.canvas clearRange];[self refreshTracks:-1];[self ensureStrips];[self rebuildGraph];[self message:@"Traccia MIDI rimossa"];
}
- (void)contextInstrument:(NSMenuItem*)item{if(busy)return;[self.instrumentMenu selectItemAtIndex:[item.representedObject integerValue]];[self chooseUnit:NO];}
- (void)contextEffect:(NSMenuItem*)item{if(busy)return;[self.effectMenu selectItemAtIndex:[item.representedObject integerValue]];[self chooseUnit:YES];}
- (NSMenu*)contextMenuForTrack:(NSInteger)i includeRegions:(BOOL)regions{
    NSMenu*m=[[NSMenu alloc]initWithTitle:@"Traccia"];m.autoenablesItems=NO;
    NSMenuItem*(^add)(NSString*,SEL,BOOL)=^NSMenuItem*(NSString*title,SEL action,BOOL enabled){NSMenuItem*it=[m addItemWithTitle:title action:action keyEquivalent:@""];it.target=self;it.enabled=enabled;return it;};
    add(@"Nuova traccia MIDI…",@selector(addEmptyTrack:),!busy);add(@"Importa tracce MIDI…",@selector(addMidi:),!busy);add(@"Importa tracce audio…",@selector(importAudio:),!busy);add(@"Registra voce…",@selector(recordVoice:),!busy);
    if(i<0||i>=(NSInteger)working.tracks.size())return m;BOOL enabled=!busy;BOOL isAudio=self.clips[@(i)]!=nil;ChannelStrip*s=self.strips[@(i)];[m addItem:[NSMenuItem separatorItem]];
    add(@"Rinomina traccia…",@selector(renameTrack:),enabled);add(@"Sposta traccia sopra",@selector(moveTrackUp:),enabled);add(@"Sposta traccia sotto",@selector(moveTrackDown:),enabled);
    NSMenuItem*icon=add(@"Icona della traccia",NULL,enabled);NSMenu*icons=[NSMenu new];icons.autoenablesItems=NO;for(NSString*item in @[@"🎹 Pianoforte",@"🎤 Voce",@"🎸 Chitarra",@"🎻 Archi",@"🥁 Batteria",@"🎷 Fiati",@"🎺 Ottoni",@"🎵 MIDI",@"〰 Audio",@"⬡ Synth",@"● Generica"]){NSMenuItem*x=[icons addItemWithTitle:item action:@selector(chooseTrackIcon:) keyEquivalent:@""];x.target=self;x.representedObject=@[@(i),[item componentsSeparatedByString:@" "][0]];x.enabled=enabled;}icon.submenu=icons;NSMenuItem*mute=add(@"Mute",@selector(toggleTrackMute:),enabled);mute.state=working.tracks[i].muted?NSControlStateValueOn:NSControlStateValueOff;NSMenuItem*solo=add(@"Solo",@selector(toggleTrackSolo:),enabled);solo.state=s.solo?NSControlStateValueOn:NSControlStateValueOff;
    if(!isAudio){NSMenuItem*instrument=add(@"Strumento AU",NULL,enabled);NSMenu*sub=[[NSMenu alloc]initWithTitle:@"Strumento AU"];sub.autoenablesItems=NO;for(NSInteger j=0;j<(NSInteger)self.instrumentMenu.numberOfItems;j++){NSMenuItem*x=[sub addItemWithTitle:[self.instrumentMenu itemTitleAtIndex:j] action:@selector(contextInstrument:) keyEquivalent:@""];x.target=self;x.representedObject=@(j);x.enabled=enabled;x.state=j==self.instrumentMenu.indexOfSelectedItem?NSControlStateValueOn:NSControlStateValueOff;}instrument.submenu=sub;add(@"Apri strumento",@selector(openInstrument:),enabled&&s.instrument);}
    NSMenuItem*effect=add(@"Aggiungi effetto AU",NULL,enabled);NSMenu*fx=[[NSMenu alloc]initWithTitle:@"Effetto AU"];fx.autoenablesItems=NO;for(NSInteger j=0;j<(NSInteger)self.effectMenu.numberOfItems;j++){NSMenuItem*x=[fx addItemWithTitle:[self.effectMenu itemTitleAtIndex:j] action:@selector(contextEffect:) keyEquivalent:@""];x.target=self;x.representedObject=@(j);x.enabled=enabled;x.state=j==self.effectMenu.indexOfSelectedItem?NSControlStateValueOn:NSControlStateValueOff;}effect.submenu=fx;add(@"Apri effetto",@selector(openEffect:),enabled&&s.insert);
    [m addItem:[NSMenuItem separatorItem]];add(@"Ingrandisci traccia",@selector(zoomRowUp:),enabled);add(@"Riduci traccia",@selector(zoomRowDown:),enabled);if(isAudio)add(@"Posizione audio…",@selector(audioOffset:),enabled);
    if(regions){BOOL has=[self.canvas hasRange]&&self.canvas.selectionTrack==i;[m addItem:[NSMenuItem separatorItem]];add(@"Dividi allo split / selezione",@selector(splitRegion:),enabled);add(@"Taglia",@selector(cutRegion:),enabled&&has);add(@"Copia",@selector(copyRegion:),enabled&&has);add(@"Incolla al cursore",@selector(pasteRegion:),enabled&&clipboardKind);add(@"Duplica dopo la selezione",@selector(duplicateRegion:),enabled&&has);add(@"Sposta…",@selector(moveRegion:),enabled&&has);add(@"Ritaglia: mantieni selezione",@selector(trimRegion:),enabled&&has);add(@"Elimina selezione",@selector(deleteRegion:),enabled&&has);add(@"Deseleziona",@selector(clearRegionSelection:),has);}
    [m addItem:[NSMenuItem separatorItem]];add(@"Rimuovi traccia…",isAudio?@selector(removeAudio:):@selector(removeMidiTrack:),enabled);return m;
}
