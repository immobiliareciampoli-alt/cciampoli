// Included in Studio's implementation.
- (BOOL)prepareClick {
    if(self.clickPlayer&&[self.engine.attachedNodes containsObject:self.clickPlayer])return YES;
    @try{self.clickPlayer=[AVAudioPlayerNode new];[self.engine attachNode:self.clickPlayer];double rate=[self.engine.mainMixerNode outputFormatForBus:0].sampleRate;if(rate<=0)rate=44100;AVAudioFormat*fmt=[[AVAudioFormat alloc]initStandardFormatWithSampleRate:rate channels:2];[self.engine connect:self.clickPlayer to:self.engine.mainMixerNode format:fmt];self.clickPlayer.volume=.35;return YES;}@catch(NSException*x){[self message:x.reason];return NO;}
}
- (BOOL)scheduleClickFrom:(double)seconds {
    [self.clickPlayer stop];if(!self.clickEnabled||self.capture||!self.clickPlayer||!self.engine.isRunning)return NO;
    TempoClock clock(working);double end=clock.seconds((double)working.end()/working.ppq);if(recording)end=std::max(end,seconds+1800);
    AVAudioFormat*fmt=[self.clickPlayer outputFormatForBus:0];double rate=fmt.sampleRate;if(rate<=0||end<=seconds)return NO;
    auto buffer=^(BOOL strong){AVAudioFrameCount n=(AVAudioFrameCount)llround(rate*.035);AVAudioPCMBuffer*b=[[AVAudioPCMBuffer alloc]initWithPCMFormat:fmt frameCapacity:n];b.frameLength=n;for(AVAudioFrameCount j=0;j<n;j++){double x=(double)j/rate;float p=(strong?.8:.45)*sin(2*M_PI*(strong?1650.:1050.)*x)*exp(-x*120.)*std::min(1.,x*1800.);for(AVAudioChannelCount c=0;c<fmt.channelCount;c++)b.floatChannelData[c][j]=p;}return b;};
    AVAudioPCMBuffer*high=buffer(YES),*low=buffer(NO);
    std::map<Tick,std::pair<int,int>> meters{{0,{4,4}}};for(auto&t:working.tracks)for(auto&e:t.events)if(e.status==0xff&&e.type==0x58&&e.bytes.size()>=2&&e.bytes[0]>0&&e.bytes[0]<=32&&e.bytes[1]<=5)meters[e.tick]={e.bytes[0],1<<e.bytes[1]};
    size_t scheduled=0;double startBeat=clock.beat(seconds),endBeat=clock.beat(end);
    for(auto it=meters.begin();it!=meters.end()&&scheduled<60000;it++){
        double first=(double)it->first/working.ppq,step=4./it->second.second;auto next=std::next(it);double limit=next==meters.end()?endBeat:std::min(endBeat,(double)next->first/working.ppq);long long k=std::max(0LL,(long long)ceil((startBeat-first)/step-1e-8));
        for(;first+k*step<limit-1e-8&&scheduled<60000;k++){double delay=clock.seconds(first+k*step)-seconds;if(delay<-.00001)continue;AVAudioTime*t=[AVAudioTime timeWithSampleTime:llround(std::max(0.,delay)*rate) atRate:rate];[self.clickPlayer scheduleBuffer:k%it->second.first==0?high:low atTime:t options:0 completionHandler:nil];scheduled++;}
    }
    return scheduled>0;
}
- (void)playScheduledClickAt:(uint64_t)host {if(self.engine.isInManualRenderingMode)[self.clickPlayer play];else [self.clickPlayer playAtTime:[AVAudioTime timeWithHostTime:host]];}
- (void)startClickFrom:(double)seconds host:(uint64_t)host {if([self scheduleClickFrom:seconds])[self playScheduledClickAt:host];}
- (void)toggleClick:(id)sender {
    (void)sender;if(self.capture)return;self.clickEnabled=!self.clickEnabled;self.clickButton.state=self.clickEnabled?NSControlStateValueOn:NSControlStateValueOff;self.clickButton.contentTintColor=self.clickEnabled?accent():ink();[self.clickPlayer stop];if(self.clickEnabled&&transportRunning&&self.engine.isRunning){double lead=.015;double pos=playStartSeconds+std::max(0.,NSProcessInfo.processInfo.systemUptime-playStarted+lead);[self startClickFrom:pos host:mach_absolute_time()+[AVAudioTime hostTimeForSeconds:lead]];}[self message:self.clickEnabled?@"Metronomo attivo · escluso dal mix WAV":@"Metronomo disattivato"];
}
// Keep capture and application separate: find an exact beat in the waveform or
// piano roll with the playhead, then tell the click which musical beat it is.
- (void)tempoDialog:(id)sender{
    (void)sender;if(!loaded||busy){[self message:@"Apri o crea prima un progetto"];return;}
    NSAlert*a=[NSAlert new];a.messageText=@"Tempo e sincronizzazione";a.informativeText=@"Scegli se modificare il BPM del progetto, allineare una traccia audio alla griglia oppure fare seguire il click alla tua esecuzione.";
    [a addButtonWithTitle:@"Tempo progetto…"];[a addButtonWithTitle:@"Annulla"];NSPopUpButton*p=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(0,0,390,28) pullsDown:NO];
    [p addItemsWithTitles:@[@"Cambia BPM del progetto (MIDI / audio)",@"Allinea traccia WAV/audio al metronomo",@"Metronomo segue l’esecuzione",@"Aggiungi punto tempo al cursore"]];a.accessoryView=p;a.buttons.firstObject.title=@"Continua…";if([a runModal]!=NSAlertFirstButtonReturn)return;
    switch(p.indexOfSelectedItem){case 0:[self changeProjectTempo:nil];break;case 1:[self alignAudioTempo:nil];break;case 2:[self followRecordedTempo:nil];break;case 3:[self addTempoAnchor:nil];break;}
}
- (void)applyTempoStretch:(const Midi&)proposed maps:(const std::map<size_t,ciapo::sync::Map>&)maps{
    if(busy||maps.empty())return;[self pause];busy=YES;[self syncInspector];[self message:@"Sincronizzazione audio · mantieni aperto il progetto…"];
    NSDictionary<NSNumber*,AudioClip*>*source=[self.clips copy];Midi snapshot=proposed;auto jobs=maps;NSUInteger generation=projectGeneration;__weak Studio*ws=self;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{@autoreleasepool{
        NSMutableDictionary*result=[NSMutableDictionary dictionary];NSString*failure=nil;
        @try{try{
            NSUInteger used=0;for(NSNumber*i in source)if(!jobs.count(i.unsignedIntegerValue))used+=[source[i] byteSize];
            for(auto&entry:jobs){NSNumber*k=@(entry.first);AudioClip*c=source[k];if(!c)throw std::runtime_error("Traccia audio non trovata");NSError*e=nil;
                AudioClip*replacement=stretchedClip(c,entry.second,AUDIO_CAP-std::min<NSUInteger>(used,AUDIO_CAP),&e);if(!replacement){failure=e.localizedDescription?:@"Time Stretch non riuscito";break;}used+=replacement.byteSize;result[k]=replacement;
            }
        }catch(const std::exception&e){failure=ns(e.what());}}@catch(NSException*x){failure=x.reason;}
        dispatch_async(dispatch_get_main_queue(),^{Studio*self=ws;if(!self||self->projectGeneration!=generation)return;
            self->busy=NO;if(failure||result.count!=jobs.size()){[self syncInspector];[self message:failure?:@"Sincronizzazione interrotta"];return;}
            [self rememberEdit];[self.engine stop];for(NSNumber*k in result){AudioClip*old=self.clips[k];for(AVAudioNode*n in @[old.player,old.converter])if([self.engine.attachedNodes containsObject:n])[self.engine detachNode:n];self.clips[k]=result[k];}
            self->working=snapshot;self->tempoAnchors.clear();[self updateAudioEnds];[self rebuildGraph];[self reloadTrackRows];[self message:@"Audio sincronizzato senza cambiare intonazione · ⌘Z annulla"];
        });
    }});
}
- (void)changeProjectTempo:(id)sender {
    (void)sender;if(!loaded||busy)return;NSInteger i=[self selectedTrack];AudioClip*c=self.clips[@(i)];double old=60000000./working.tempoAt(0);
    BOOL resume=transportRunning;[self pause];ciapo::tempo::Estimate estimate;if(c){NSError*e=nil;estimate=estimateAudioTempo(c,&e);}
    NSAlert*a=[NSAlert new];a.messageText=@"Tempo del progetto";a.informativeText=c&&estimate.bpm>0?[NSString stringWithFormat:@"BPM stimati della traccia: %.1f (controlla metà/doppio tempo). Il MIDI segue la griglia. Attiva l’opzione audio per preservare l’intonazione modificando la durata.",estimate.bpm]:@"Il MIDI segue sempre il nuovo BPM. Puoi adattare anche tutte le tracce audio senza modificarne l’intonazione.";
    NSView*v=[[NSView alloc]initWithFrame:NSMakeRect(0,0,390,92)];NSTextField*bpm=[[NSTextField alloc]initWithFrame:NSMakeRect(150,63,235,26)];bpm.stringValue=[NSString stringWithFormat:@"%.2f",old];[v addSubview:bpm];[v addSubview:label(@"Nuovo BPM",NSMakeRect(0,65,145,22),13,NSColor.labelColor)];
    NSButton*audio=[NSButton checkboxWithTitle:@"Adatta anche tutte le tracce audio (Time Stretch)" target:nil action:NULL];audio.frame=NSMakeRect(0,3,390,25);audio.enabled=self.clips.count>0;audio.state=self.clips.count?NSControlStateValueOn:NSControlStateValueOff;[v addSubview:audio];[v addSubview:label([NSString stringWithFormat:@"Tempo iniziale: %.1f BPM",old],NSMakeRect(0,36,380,22),12,NSColor.secondaryLabelColor)];a.accessoryView=v;[a addButtonWithTitle:@"Applica tempo"];[a addButtonWithTitle:@"Annulla"];
    if([a runModal]!=NSAlertFirstButtonReturn){if(resume&&sequenceValid)[self startPlayback];return;}
    double n=0;NSScanner*scan=[NSScanner scannerWithString:[bpm.stringValue stringByReplacingOccurrencesOfString:@"," withString:@"."]];if(![scan scanDouble:&n]||!scan.isAtEnd){[self message:@"BPM non validi"];return;}
    try{Midi next=working;ciapo::tempo::scale(next,n);
        if(audio.state==NSControlStateValueOn&&self.clips.count&&fabs(n-old)>.0001){
            ciapo::sync::Map map{{{0,0},{1,old/n}}};std::map<size_t,ciapo::sync::Map> maps;for(NSNumber*k in self.clips)maps[k.unsignedIntegerValue]=map;[self applyTempoStretch:next maps:maps];return;
        }
        [self rememberEdit];working=std::move(next);tempoAnchors.clear();[self updateAudioEnds];[self rebuildSequence];[self reloadTrackRows];[self message:[NSString stringWithFormat:@"Tempo iniziale %.2f BPM · griglia e MIDI aggiornati · ⌘Z annulla",n]];
    }catch(const std::exception&e){[self message:ns(e.what())];}if(resume&&sequenceValid)[self startPlayback];
}
- (void)addTempoAnchor:(id)sender{
    (void)sender;if(!loaded||busy)return;[self pause];double sec=TempoClock(working).seconds(cursor);
    NSAlert*a=[NSAlert new];a.messageText=@"Punto di sincronizzazione";a.informativeText=[NSString stringWithFormat:@"Cursore a %.3f secondi. Indica il beat musicale che vuoi far corrispondere a questo punto (beat 1 = inizio; ogni quarto aggiunge 1). %lu punti raccolti.",sec,(unsigned long)tempoAnchors.size()];
    NSTextField*f=[[NSTextField alloc]initWithFrame:NSMakeRect(0,0,320,26)];f.stringValue=[NSString stringWithFormat:@"%.0f",round(cursor)+1];a.accessoryView=f;[a addButtonWithTitle:@"Aggiungi punto"];[a addButtonWithTitle:@"Annulla"];[a addButtonWithTitle:@"Cancella punti"];NSModalResponse r=[a runModal];if(r==NSAlertThirdButtonReturn){tempoAnchors.clear();[self message:@"Punti tempo azzerati"];return;}if(r!=NSAlertFirstButtonReturn)return;
    NSScanner*s=[NSScanner scannerWithString:[f.stringValue stringByReplacingOccurrencesOfString:@"," withString:@"."]];double beat=0;if(![s scanDouble:&beat]||!s.isAtEnd||!std::isfinite(beat)||beat<1||beat>500000||tempoAnchors.size()>=256){[self message:@"Beat non valido o troppi punti"];return;}
    tempoAnchors.erase(std::remove_if(tempoAnchors.begin(),tempoAnchors.end(),[&](auto&p){return fabs(p.second-sec)<.0005;}),tempoAnchors.end());tempoAnchors.push_back({sec,beat-1});std::sort(tempoAnchors.begin(),tempoAnchors.end(),[](auto&x,auto&y){return x.second<y.second;});[self message:[NSString stringWithFormat:@"Punto tempo aggiunto · %.3f s → beat %.2f · %lu punti",sec,beat,(unsigned long)tempoAnchors.size()]];
}
- (BOOL)editTempoAnchors:(std::vector<ciapo::sync::Anchor>&)points title:(NSString*)title explanation:(NSString*)explanation{
    NSAlert*a=[NSAlert new];a.messageText=title;a.informativeText=explanation;
    NSScrollView*scroll=[[NSScrollView alloc]initWithFrame:NSMakeRect(0,0,410,178)];scroll.hasVerticalScroller=YES;scroll.borderType=NSBezelBorder;
    NSTextView*t=[[NSTextView alloc]initWithFrame:scroll.contentView.bounds];t.font=[NSFont monospacedSystemFontOfSize:13 weight:NSFontWeightRegular];t.automaticQuoteSubstitutionEnabled=NO;t.automaticDashSubstitutionEnabled=NO;t.verticallyResizable=YES;t.autoresizingMask=NSViewWidthSizable;scroll.documentView=t;
    NSMutableString*str=[NSMutableString string];for(auto&p:points)[str appendFormat:@"%.6f ; %.4f\n",p.second,p.beat+1];t.string=str;a.accessoryView=scroll;[a addButtonWithTitle:@"Applica"];[a addButtonWithTitle:@"Annulla"];if([a runModal]!=NSAlertFirstButtonReturn)return NO;
    std::vector<ciapo::sync::Anchor> parsed;for(NSString*line in [t.string componentsSeparatedByCharactersInSet:NSCharacterSet.newlineCharacterSet]){
        NSString*trim=[line stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet];if(!trim.length)continue;NSArray*cols=[trim componentsSeparatedByString:@";"];if(cols.count!=2){[self message:@"Usa una riga per punto: secondi ; beat"];return NO;}
        double vals[2]={};for(int j=0;j<2;j++){NSScanner*scan=[NSScanner scannerWithString:[cols[j] stringByReplacingOccurrencesOfString:@"," withString:@"."]];if(![scan scanDouble:&vals[j]]||!scan.isAtEnd||!std::isfinite(vals[j])){[self message:@"Punto tempo non numerico"];return NO;}}parsed.push_back({vals[0],vals[1]-1});
    }
    try{points=ciapo::sync::validateAnchors(parsed);return YES;}catch(const std::exception&e){[self message:ns(e.what())];return NO;}
}
- (void)alignAudioTempo:(id)sender{
    (void)sender;if(!loaded||busy)return;NSInteger i=[self selectedTrack];AudioClip*c=self.clips[@(i)];if(!c){[self message:@"Seleziona la traccia WAV o audio da sincronizzare"];return;}[self pause];
    std::vector<ciapo::sync::Anchor> points=tempoAnchors;NSError*e=nil;auto estimated=estimateAudioTempo(c,&e);double bpm=estimated.bpm>0?estimated.bpm:60000000./working.tempoAt(0);
    if(points.size()<2){
        NSAlert*a=[NSAlert new];a.messageText=@"Tempo originale della traccia";a.informativeText=@"Indica il BPM effettivo del file (la stima può essere a metà o al doppio). Indica poi il secondo del primo colpo e il beat di destinazione. Potrai aggiungere altri punti per correggere le variazioni durante il brano.";
        NSView*v=[[NSView alloc]initWithFrame:NSMakeRect(0,0,370,90)];NSArray*titles=@[@"BPM audio originale",@"Secondi primo colpo",@"Beat di destinazione"];NSArray*initial=@[@(bpm),@(std::max(0.,c.startSeconds)),@(round(TempoClock(working).beat(std::max(0.,c.startSeconds)))+1)];NSMutableArray<NSTextField*>*fields=[NSMutableArray array];
        for(int j=0;j<3;j++){CGFloat y=62-j*30;[v addSubview:label(titles[j],NSMakeRect(0,y+3,192,22),12,NSColor.labelColor)];NSTextField*f=[[NSTextField alloc]initWithFrame:NSMakeRect(195,y,170,25)];f.stringValue=[NSString stringWithFormat:@"%.3f",[initial[j] doubleValue]];[v addSubview:f];[fields addObject:f];}
        a.accessoryView=v;[a addButtonWithTitle:@"Continua…"];[a addButtonWithTitle:@"Annulla"];if([a runModal]!=NSAlertFirstButtonReturn)return;double vals[3]={};for(int j=0;j<3;j++){NSScanner*scan=[NSScanner scannerWithString:[fields[j].stringValue stringByReplacingOccurrencesOfString:@"," withString:@"."]];if(![scan scanDouble:&vals[j]]||!scan.isAtEnd||!std::isfinite(vals[j])){[self message:@"Valori tempo non validi"];return;}}
        if(vals[0]<20||vals[0]>300||vals[2]<1||fabs(vals[1])>7200){[self message:@"Valori tempo fuori gamma"];return;}points={{vals[1],vals[2]-1},{vals[1]+4*60/vals[0],vals[2]+3}};
    }
    if(![self editTempoAnchors:points title:@"Allinea audio al metronomo" explanation:@"Ogni riga: secondi assoluti nella timeline originale ; beat di destinazione. Aggiungi punti nelle zone che accelerano o rallentano. Le note MIDI e la griglia rimangono invariate. La copia audio mantiene l’intonazione."])return;
    try{auto map=ciapo::sync::audioMap(working,points);std::map<size_t,ciapo::sync::Map> maps{{(size_t)i,map}};
        if(self.clips.count>1){NSAlert*a=[NSAlert new];a.messageText=@"Applica la stessa mappa audio";a.informativeText=@"Se le tracce sono stem della stessa esecuzione, applica gli stessi punti a tutte per conservarne l’allineamento.";[a addButtonWithTitle:@"Traccia selezionata"];[a addButtonWithTitle:@"Tutte le tracce audio"];[a addButtonWithTitle:@"Annulla"];NSModalResponse r=[a runModal];if(r==NSAlertThirdButtonReturn)return;if(r==NSAlertSecondButtonReturn)for(NSNumber*k in self.clips)maps[k.unsignedIntegerValue]=map;}
        [self applyTempoStretch:working maps:maps];}catch(const std::exception&ex){[self message:ns(ex.what())];}
}
- (void)followRecordedTempo:(id)sender{
    (void)sender;if(!loaded||busy)return;[self pause];auto points=tempoAnchors;AudioClip*c=self.clips[@([self selectedTrack])];
    if(points.empty()){double bpm=60000000./working.tempoAt(0);if(c){NSError*e=nil;auto estimate=estimateAudioTempo(c,&e);if(estimate.bpm>0)bpm=estimate.bpm;}points={{0,0},{4*60/bpm,4}};}
    else if(std::none_of(points.begin(),points.end(),[](auto&p){return fabs(p.second)<.0005;}))points.insert(points.begin(),{0,0});
    if(![self editTempoAnchors:points title:@"Metronomo segue l’esecuzione" explanation:@"Righe: secondi assoluti ; beat musicale (beat 1 = 0 s, beat 5 = inizio seconda battuta in 4/4). I punti generano cambi di BPM; WAV e tempi assoluti delle note MIDI restano invariati."])return;
    try{Midi next=ciapo::sync::follow(working,points);double sec=TempoClock(working).seconds(cursor);[self rememberEdit];working=std::move(next);tempoAnchors.clear();[self updateAudioEnds];cursor=TempoClock(working).beat(sec);[self rebuildSequence];[self reloadTrackRows];[self message:@"Mappa tempo applicata · click segue l’esecuzione · ⌘Z annulla"];}catch(const std::exception&e){[self message:ns(e.what())];}
}
