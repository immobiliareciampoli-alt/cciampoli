- (void)importDroppedAudio:(NSArray<NSURL*>*)urls beat:(double)beat track:(NSInteger)target{
    if(busy)return;BOOL resume=transportRunning;[self pause];double start=loaded?TempoClock(working).seconds(std::max(0.,beat)):0;double cue=start;NSUInteger added=0;NSMutableArray*errors=[NSMutableArray array];
    for(NSURL*u in urls){
        if(!u.isFileURL)continue;if(visibleTracks.size()>=32||self.clips.count>=16){[errors addObject:@"Limite tracce raggiunto"];break;}
        NSError*e=nil;AudioClip*c=copyClip(u,u.lastPathComponent.stringByDeletingPathExtension,start,&e);
        if(c&&self.clips[@(target)]){
            AudioClip*dest=self.clips[@(target)];double length=c.sourceDuration;auto slice=c->regions;for(auto&r:slice)r.at-=start;
            if([self confirmOverwrite:!ciapo::region::copyAudio(dest->regions,start,start+length,dest.file.processingFormat.sampleRate).empty()]){
                @try{try{[self.engine stop];NSUInteger total=[self audioBytes]-dest.byteSize;AudioClip*merged=mergeAudioMedia(dest,c,slice,start,length,AUDIO_CAP-total,&e);if(merged){[self rememberEdit];for(AVAudioNode*n in @[dest.player,dest.converter])if([self.engine.attachedNodes containsObject:n])[self.engine detachNode:n];self.clips[@(target)]=merged;[self updateAudioEnds];[self rebuildGraph];[self selectTrackIndex:target];added++;start+=length;}else [errors addObject:[NSString stringWithFormat:@"%@: %@",u.lastPathComponent,e.localizedDescription?:@"unione audio non riuscita"]];}catch(const std::exception&ex){[errors addObject:ns(ex.what())];}}@catch(NSException*x){[errors addObject:x.reason];}
            }
        }else if(c&&[self addAudioClip:c])added++;else [errors addObject:[NSString stringWithFormat:@"%@: %@",u.lastPathComponent?:@"file",e.localizedDescription?:@"audio non supportato o limite progetto"]];
    }
    if(resume&&sequenceValid)[self startPlayback];else if(added&&sequenceValid)[self seek:TempoClock(working).beat(cue) resume:NO];
    [self message:[NSString stringWithFormat:@"%lu file audio importati%@%@%@",(unsigned long)added,added&&sequenceValid?@" · Play per ascoltare":added?@" · motore audio non pronto":@"",errors.count?@" · non importati: ":@"",errors.count?[errors componentsJoinedByString:@", "]:@""]];
}
- (void)moveDraggedAudioFrom:(NSInteger)source to:(NSInteger)target start:(double)a end:(double)b destination:(double)at{
    if(busy||source<0||!self.clips[@(source)]||at<0)return;AudioClip*c=self.clips[@(source)];
    if(target>=0&&target!=source&&!self.clips[@(target)]){[self selectTrackIndex:source];[self.canvas clearRange];[self message:@"Per spostare l’audio tra corsie, scegli una traccia audio"];return;}
    if(fabs(at-a)<1e-5&&(target<0||target==source))return;BOOL resume=transportRunning;[self pause];
    try{
        TempoClock clock(working);double x=clock.seconds(a),z=clock.seconds(b),dest=clock.seconds(at),rate=c.file.processingFormat.sampleRate;
        auto slice=ciapo::region::copyAudio(c->regions,x,z,rate);if(slice.empty()){if(resume)[self startPlayback];return;}
        auto trimmed=ciapo::region::eraseAudio(c->regions,x,z,rate);
        if(target>=0&&target!=source){
            AudioClip*old=self.clips[@(target)];double dr=old.file.processingFormat.sampleRate;
            if(![self confirmOverwrite:!ciapo::region::copyAudio(old->regions,dest,dest+z-x,dr).empty()]){[self.canvas clearRange];if(resume)[self startPlayback];return;}
            [self.engine stop];NSError*e=nil;NSUInteger total=[self audioBytes]-old.byteSize;
            AudioClip*merged=mergeAudioMedia(old,c,slice,dest,z-x,AUDIO_CAP-total,&e);
            if(!merged){[self message:e.localizedDescription?:@"Spostamento non riuscito (formato o spazio audio)"];if(resume)[self startPlayback];return;}
            [self rememberEdit];c->regions=std::move(trimmed);for(AVAudioNode*n in @[old.player,old.converter])if([self.engine.attachedNodes containsObject:n])[self.engine detachNode:n];self.clips[@(target)]=merged;
            [self updateAudioEnds];[self rebuildGraph];[self selectTrackIndex:target];self.canvas.selectionTrack=target;self.canvas.selectionStart=at;self.canvas.selectionEnd=clock.beat(dest+z-x);[self updateRangeLabel];[self message:@"Regione trasferita nella corsia audio · ⌘Z annulla"];if(resume&&sequenceValid)[self startPlayback];return;
        }
        if(![self confirmOverwrite:!ciapo::region::copyAudio(trimmed,dest,dest+z-x,rate).empty()]){[self.canvas clearRange];if(resume)[self startPlayback];return;}
        auto next=ciapo::region::pasteAudio(trimmed,slice,z-x,dest,rate,c.file.length);
        [self rememberEdit];c->regions=std::move(next);[self selectTrackIndex:source];self.canvas.selectionTrack=source;self.canvas.selectionStart=at;self.canvas.selectionEnd=clock.beat(dest+z-x);
        [self finishRegionChange:@"Regione audio spostata · ⌘Z annulla"];if(resume&&sequenceValid)[self startPlayback];
    }catch(const std::exception&e){[self message:ns(e.what())];if(resume&&sequenceValid)[self startPlayback];}
}
// Included in Studio's implementation.
- (NSUInteger)audioBytes {NSUInteger n=0;for(AudioClip*c in self.clips.allValues)n+=c.byteSize;return n;}
- (void)prepareAudioOnlyProject:(NSString*)name{
    if(loaded)return;Midi m;m.tracks.resize(1);m.tracks[0].events={{0,0xff,0x51,{7,161,32}}};working=m;original=m;loaded=YES;projectGeneration++;self.projectURL=nil;self.sourceURL=[NSURL fileURLWithPath:[(name.length?name:@"Audio") stringByAppendingPathExtension:@"mid"]];self.fileName.stringValue=self.sourceURL.lastPathComponent.stringByDeletingPathExtension;notationDirty=chartDirty=YES;cursor=0;
}
- (void)updateAudioEnds {
    TempoClock clock(working);for(NSNumber*i in self.clips){AudioClip*c=self.clips[i];size_t j=i.unsignedIntegerValue;Tick end=llround(clock.beat(std::max(0.,c.endSeconds))*working.ppq);if(j<working.tracks.size())ciapo::audio::setAudioEnd(working.tracks[j],end);if(j<original.tracks.size())ciapo::audio::setAudioEnd(original.tracks[j],end);}
}
- (BOOL)addAudioClip:(AudioClip*)c {
    if(!c||visibleTracks.size()>=32||self.clips.count>=16||c.byteSize>AUDIO_CAP-[self audioBytes])return NO;
    [self prepareAudioOnlyProject:c.name];NSInteger idx=working.tracks.size();std::string name=c.name.UTF8String?: "Audio";Track t;t.events={{0,0xff,3,Bytes(name.begin(),name.end())},{0,0xb0,0,{123,0}}};
    working.tracks.push_back(t);original.tracks.push_back(t);working.format=original.format=1;self.clips[@(idx)]=c;[self updateAudioEnds];editUndo.clear();audioUndo.clear();[self.undoChords removeAllObjects];[self.undoMedia removeAllObjects];[self.undoLyrics removeAllObjects];notationDirty=chartDirty=YES;[self refreshTracks:idx];[self ensureStrips];[self rebuildGraph];[self.modeControl setSelectedSegment:0];[self canvasMode:self.modeControl];return YES;
}
- (void)importAudio:(id)sender{
    (void)sender;if(busy)return;[self pause];NSOpenPanel*p=[NSOpenPanel openPanel];p.allowedContentTypes=@[UTTypeAudio];p.allowsMultipleSelection=YES;p.message=@"Importa le tracce audio; ogni file avrà il proprio canale e mixer";if([p runModal]!=NSModalResponseOK)return;
    NSAlert*a=[NSAlert new];a.messageText=@"Posizione delle tracce audio";a.informativeText=@"Importa tutte le tracce dall'inizio per gli stem che hai esportato insieme, oppure dalla posizione corrente.";[a addButtonWithTitle:@"Dall’inizio"];[a addButtonWithTitle:@"Dal cursore"];[a addButtonWithTitle:@"Annulla"];NSModalResponse r=[a runModal];if(r==NSAlertThirdButtonReturn)return;
    double start=r==NSAlertSecondButtonReturn&&loaded?TempoClock(working).seconds(cursor):0;NSUInteger added=0;NSMutableArray*errors=[NSMutableArray array];
    for(NSURL*u in p.URLs){if(visibleTracks.size()>=32||self.clips.count>=16){[errors addObject:@"Limite di 32 tracce totali / 16 audio raggiunto"];break;}NSError*e=nil;AudioClip*c=copyClip(u,u.lastPathComponent.stringByDeletingPathExtension,start,&e);if(!c){[errors addObject:[NSString stringWithFormat:@"%@: %@",u.lastPathComponent,e.localizedDescription?:@"audio non supportato o troppo grande"]];continue;}if(![self addAudioClip:c]){[errors addObject:@"Limite di 200 MB audio per progetto raggiunto"];break;}added++;}
    if(errors.count){NSAlert*w=[NSAlert new];w.messageText=@"Alcuni file non sono stati importati";w.informativeText=[errors componentsJoinedByString:@"\n"];[w addButtonWithTitle:@"OK"];[w runModal];}
    if(added&&sequenceValid)[self seek:TempoClock(working).beat(start) resume:NO];[self message:[NSString stringWithFormat:@"%lu tracce audio importate%@",(unsigned long)added,added&&sequenceValid?@" · Play per ascoltare":added?@" · motore audio non pronto":@""]];
}
- (void)audioOffset:(id)sender {
    (void)sender;if(busy)return;AudioClip*c=self.clips[@([self selectedTrack])];if(!c){[self message:@"Seleziona una traccia audio"];return;}[self pause];
    NSAlert*a=[NSAlert new];a.messageText=[NSString stringWithFormat:@"Posizione · %@",c.name];a.informativeText=@"Imposta il tempo di inizio assoluto in secondi. Valori negativi anticipano la traccia tagliando la parte precedente all'inizio del progetto.";
    NSTextField*f=[[NSTextField alloc]initWithFrame:NSMakeRect(0,0,350,27)];f.stringValue=[NSString stringWithFormat:@"%.3f",c.startSeconds];a.accessoryView=f;[a addButtonWithTitle:@"Applica"];[a addButtonWithTitle:@"Annulla"];if([a runModal]!=NSAlertFirstButtonReturn)return;NSString*value=[f.stringValue stringByReplacingOccurrencesOfString:@"," withString:@"."];NSScanner*s=[NSScanner scannerWithString:value];double x;if(![s scanDouble:&x]||!s.isAtEnd||!std::isfinite(x)||(c.duration>0&&x<=-c.duration)||fabs(x)>7200){[self message:@"Offset non valido"];return;}try{auto test=c->regions;double delta=x-c.startSeconds;for(auto&r:test)r.at+=delta;ciapo::region::validate(test,c.file.length,c.file.processingFormat.sampleRate);[self rememberEdit];c.startSeconds=x;[self updateAudioEnds];}catch(const std::exception&e){[self message:ns(e.what())];return;}[self rebuildSequence];[self.canvas setNeedsDisplay:YES];[self message:[NSString stringWithFormat:@"Audio spostato a %.3f secondi",x]];
}
- (void)removeAudio:(id)sender {
    (void)sender;if(busy)return;NSInteger idx=[self selectedTrack];AudioClip*c=self.clips[@(idx)];if(!c)return;NSAlert*a=[NSAlert new];a.messageText=@"Rimuovere la traccia audio?";a.informativeText=@"Il file di origine sul Mac non verrà cancellato.";[a addButtonWithTitle:@"Rimuovi"];[a addButtonWithTitle:@"Annulla"];if([a runModal]!=NSAlertFirstButtonReturn)return;
    [self removeMixerTaps];[self pause];[self.engine stop];self.sequence=nil;sequenceValid=NO;[self closeEditors];ChannelStrip*s=self.strips[@(idx)];for(AVAudioUnit*u in s.fx)if([self.engine.attachedNodes containsObject:u])[self.engine detachNode:u];for(AVAudioNode*n in @[(id)c.player,(id)c.converter,(id)s.eq,(id)s.fader,(id)s.mixer,(id)s.compressor?:[NSNull null],(id)s.insert?:[NSNull null]])if([n isKindOfClass:[AVAudioNode class]]&&[self.engine.attachedNodes containsObject:n])[self.engine detachNode:n];
    [self.strips removeObjectForKey:@(idx)];[self.trackIcons removeObjectForKey:@(idx)];[self.clips removeObjectForKey:@(idx)];if(clipboardKind==2&&clipboardTrack==idx)clipboardKind=0;working.tracks[idx].events.clear();original.tracks[idx].events.clear();if(visibleTracks.size()==1){Track empty;empty.events={{0,0xff,3,{'P','i','a','n','o'}},{0,0xb0,0,{123,0}}};working.tracks[idx]=empty;original.tracks[idx]=empty;}editUndo.clear();audioUndo.clear();[self.undoChords removeAllObjects];[self.undoMedia removeAllObjects];[self.undoLyrics removeAllObjects];[self refreshTracks:-1];[self ensureStrips];[self rebuildGraph];[self message:@"Traccia audio rimossa dal progetto"];
}
- (void)recordVoice:(id)sender {
    (void)sender;if(recording){[self finishRecording];return;}if(busy)return;if(visibleTracks.size()>=32||self.clips.count>=16||[self audioBytes]>AUDIO_CAP-1024*1024){[self message:@"Non c'è spazio per un'altra traccia audio nel progetto"];return;}
    [self pause];NSAlert*a=[NSAlert new];a.messageText=@"Registra una traccia vocale";a.informativeText=@"Registrerà il microfono predefinito del Mac dalla posizione corrente, mentre il progetto suona. Per evitare rientri usa le cuffie. Nessun audio viene inviato online. Premi Stop o REC per terminare.";[a addButtonWithTitle:@"Registra"];[a addButtonWithTitle:@"Annulla"];if([a runModal]!=NSAlertFirstButtonReturn)return;
    AVAuthorizationStatus auth=[AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio];if(auth==AVAuthorizationStatusAuthorized){[self beginRecording];return;}if(auth==AVAuthorizationStatusDenied||auth==AVAuthorizationStatusRestricted){[self message:@"Accesso microfono negato: autorizza Ciapò Studio in Privacy e Sicurezza"];return;}
    busy=YES;[self syncInspector];__weak Studio*ws=self;[AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL granted){dispatch_async(dispatch_get_main_queue(),^{Studio*strongSelf=ws;if(!strongSelf)return;strongSelf->busy=NO;if(granted)[strongSelf beginRecording];else{[strongSelf syncInspector];[strongSelf message:@"Microfono non autorizzato"];}});}];
}
- (void)beginRecording {
    if(recording||busy)return;[self prepareAudioOnlyProject:@"Registrazione"];BOOL backing=sequenceValid;recordOffset=TempoClock(working).seconds(cursor);NSURL*u=mediaTemp(@"wav");NSError*e=nil;
    NSDictionary*settings=@{AVFormatIDKey:@(kAudioFormatLinearPCM),AVSampleRateKey:@44100,AVNumberOfChannelsKey:@2,AVLinearPCMBitDepthKey:@16,AVLinearPCMIsFloatKey:@NO,AVLinearPCMIsBigEndianKey:@NO};
    self.recorder=[[AVAudioRecorder alloc]initWithURL:u settings:settings error:&e];BOOL ready=self.recorder&&[self.recorder prepareToRecord];
    if(!ready){self.recorder=nil;[[NSFileManager defaultManager]removeItemAtURL:u error:NULL];NSMutableDictionary*mono=[settings mutableCopy];mono[AVNumberOfChannelsKey]=@1;self.recorder=[[AVAudioRecorder alloc]initWithURL:u settings:mono error:&e];ready=self.recorder&&[self.recorder prepareToRecord];}
    if(!ready){[self message:e.localizedDescription?:@"Impossibile inizializzare il microfono"];self.recorder=nil;[[NSFileManager defaultManager]removeItemAtURL:u error:NULL];return;}
    NSTimeInterval maxDuration=std::min(1800.,(AUDIO_CAP-[self audioBytes]-4096)/176400.);if(![self.recorder recordForDuration:maxDuration]){[self message:@"Registrazione non avviata"];self.recorder=nil;[[NSFileManager defaultManager]removeItemAtURL:u error:NULL];return;}
    recording=YES;recordStarted=NSProcessInfo.processInfo.systemUptime;
    if(backing)[self startPlayback];else {transportRunning=YES;playStarted=recordStarted;playStartSeconds=recordOffset;if(self.clickEnabled&&[self prepareClick]){NSError*clickError=nil;if(self.engine.isRunning||[self.engine startAndReturnError:&clickError])[self startClickFrom:recordOffset host:mach_absolute_time()+[AVAudioTime hostTimeForSeconds:.01]];}}
    busy=YES;self.recordButton.title=@"■ Fine REC";[self syncInspector];[self message:@"● Registrazione microfono in corso · Stop per terminare"];
}
- (void)finishRecording {
    if(!recording)return;NSURL*u=self.recorder.url;[self.recorder stop];self.recorder=nil;recording=NO;busy=NO;[self pause];self.recordButton.title=@"● REC";
    NSError*e=nil;NSURL*stereo=stereoVoiceFile(u,&e);BOOL stereoOK=stereo!=nil;if(stereo&&![stereo isEqual:u]){[[NSFileManager defaultManager]removeItemAtURL:u error:NULL];u=stereo;}
    AudioClip*c=[[AudioClip alloc]initWithManagedURL:u name:[NSString stringWithFormat:@"Voce %lu",(unsigned long)self.clips.count+1] start:recordOffset error:&e];
    if(!c||![self addAudioClip:c]){[[NSFileManager defaultManager]removeItemAtURL:u error:NULL];[self syncInspector];[self message:e.localizedDescription?:@"Registrazione vuota o troppo grande"];return;}[self message:stereoOK?@"Registrazione stereo aggiunta · usa Posizione audio per la latenza":@"Registrazione aggiunta · conversione stereo non riuscita, originale salvato"];
}
// A single export entry point: compressed audio, PCM and existing MIDI choices.
- (void)exportMix:(id)sender {
    (void)sender;if(!loaded||busy)return;[self pause];
    NSAlert*a=[NSAlert new];a.messageText=@"Esporta brano";a.informativeText=@"Audio stereo: render offline, senza riproduzione né metronomo. Include il mix e 2 secondi di coda effetti. MIDI: esporta le note e i dati MIDI senza audio.";
    NSPopUpButton*types=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(0,0,350,28) pullsDown:NO];
    [types addItemsWithTitles:@[@"WAV · PCM 24 bit",@"WAV · PCM 16 bit",@"AIFF · PCM 24 bit",@"M4A · AAC 256 kbps",@"MIDI · tutte le tracce",@"MIDI · traccia selezionata"]];a.accessoryView=types;[a addButtonWithTitle:@"Continua…"];[a addButtonWithTitle:@"Annulla"];if([a runModal]!=NSAlertFirstButtonReturn)return;
    NSInteger choice=types.indexOfSelectedItem;if(choice>=4){[self exportMidi:choice==5];return;}
    if(!sequenceValid){[self message:@"Motore audio non pronto"];return;}
    NSString*ext=choice==2?@"aiff":choice==3?@"m4a":@"wav";
    NSSavePanel*p=[NSSavePanel savePanel];p.allowedContentTypes=@[[UTType typeWithFilenameExtension:ext]?:UTTypeAudio];p.nameFieldStringValue=[NSString stringWithFormat:@"%@ - Mix.%@",self.sourceURL.lastPathComponent.stringByDeletingPathExtension?:@"Ciapò",ext];if([p runModal]!=NSModalResponseOK)return;
    if(![self beginOfflineBounce:p.URL format:choice])return;
    NSPanel*panel=[[NSPanel alloc]initWithContentRect:NSMakeRect(0,0,380,120) styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];panel.title=@"Esporta brano";panel.releasedWhenClosed=NO;self.bouncePanel=panel;
    NSView*v=panel.contentView;[v addSubview:label(@"Rendering offline del master…",NSMakeRect(22,82,335,23),14,NSColor.labelColor,NSFontWeightMedium)];
    self.bounceProgress=[[NSProgressIndicator alloc]initWithFrame:NSMakeRect(22,51,336,18)];self.bounceProgress.indeterminate=NO;self.bounceProgress.minValue=0;self.bounceProgress.maxValue=100;[v addSubview:self.bounceProgress];[v addSubview:btn(@"Annulla",NSMakeRect(258,12,100,29),self,@selector(stop:))];
    [self.window beginSheet:panel completionHandler:nil];self.offlineBounce.pump=[NSTimer scheduledTimerWithTimeInterval:.01 target:self selector:@selector(pumpOfflineBounce:) userInfo:nil repeats:YES];
}
- (BOOL)beginOfflineBounce:(NSURL*)destination format:(NSInteger)choice{
    if(busy||!loaded||!sequenceValid)return NO;double seconds=TempoClock(working).seconds((double)working.end()/working.ppq);
    if(seconds<=0||seconds>7200){[self message:@"Durata del progetto non esportabile"];return NO;}
    [self pause];[self removeMixerTaps];[self.engine stop];bounceOldCursor=cursor;busy=YES;[self syncInspector];
    OfflineBounce*b=[OfflineBounce new];self.offlineBounce=b;b.destination=destination;
    b.formatName=choice==2?@"AIFF":choice==3?@"M4A":@"WAV";
    b.url=[destination.URLByDeletingLastPathComponent URLByAppendingPathComponent:[NSString stringWithFormat:@".ciapo-%@.%@",NSUUID.UUID.UUIDString,destination.pathExtension]];
    NSError*e=nil;
    @try{
        double rate=[self.engine.mainMixerNode outputFormatForBus:0].sampleRate;if(rate<=0)rate=44100;
        AVAudioFormat*fmt=[[AVAudioFormat alloc]initStandardFormatWithSampleRate:rate channels:2];
        if(![self.engine enableManualRenderingMode:AVAudioEngineManualRenderingModeOffline format:fmt maximumFrameCount:4096 error:&e]){[self finishOfflineBounce:NO reason:e.localizedDescription?:@"Il motore non supporta il render offline"];return NO;}
        fmt=self.engine.manualRenderingFormat;b->limit=llround((seconds+2)*fmt.sampleRate);
        NSDictionary*settings=choice==3?@{AVFormatIDKey:@(kAudioFormatMPEG4AAC),AVSampleRateKey:@(fmt.sampleRate),AVNumberOfChannelsKey:@2,AVEncoderBitRateKey:@256000}:@{AVFormatIDKey:@(kAudioFormatLinearPCM),AVSampleRateKey:@(fmt.sampleRate),AVNumberOfChannelsKey:@2,AVLinearPCMBitDepthKey:@(choice==1?16:24),AVLinearPCMIsFloatKey:@NO,AVLinearPCMIsBigEndianKey:@(choice==2),AVLinearPCMIsNonInterleaved:@NO};
        b.file=[[AVAudioFile alloc]initForWriting:b.url settings:settings commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:&e];
        b.buffer=[[AVAudioPCMBuffer alloc]initWithPCMFormat:fmt frameCapacity:4096];
        if(!b.file||!b.buffer){[self finishOfflineBounce:NO reason:e.localizedDescription?:@"Formato di esportazione non disponibile"];return NO;}
        [self.engine reset];if(![self.engine startAndReturnError:&e]){[self finishOfflineBounce:NO reason:e.localizedDescription?:@"Impossibile avviare il render offline"];return NO;}
        [self applyAllEffects];[self applyMix];self.master.enabled=NO;
        TempoClock clock(working);BOOL anySolo=NO;for(size_t i:visibleTracks)if(self.strips[@(i)].solo)anySolo=YES;
        for(size_t i:visibleTracks){ChannelStrip*strip=self.strips[@(i)];if(!stripAudible(working.tracks[i].muted,strip.solo,anySolo))continue;
            AudioClip*c=self.clips[@(i)];if(c){if(![self.engine.attachedNodes containsObject:c.player]){[self finishOfflineBounce:NO reason:@"Traccia audio non collegata"];return NO;}if([c scheduleFrom:0 engineRate:fmt.sampleRate])[c.player play];continue;}
            if(!strip.instrument||!working.tracks[i].musical())continue;
            for(auto event:working.tracks[i].events)if(event.channel()||event.status==0xf0||event.status==0xf7){
                if(event.channel()&&working.tracks[i].route>=0)event.status=(event.status&0xf0)|(working.tracks[i].route&15);
                b->events.push_back({std::max<int64_t>(0,llround(clock.seconds((double)event.tick/working.ppq)*fmt.sampleRate)),i,std::move(event)});
            }
        }
        std::stable_sort(b->events.begin(),b->events.end(),[](const BounceEvent&a,const BounceEvent&z){return a.frame<z.frame;});
    }@catch(NSException*x){[self finishOfflineBounce:NO reason:x.reason];return NO;}
    [self message:@"Esportazione offline · 0%"];return YES;
}
- (BOOL)sendOfflineEvent:(const BounceEvent&)item{
    AVAudioUnit*u=self.strips[@(item.track)].instrument;const Event&e=item.event;if(!u)return NO;
    UInt8 a=e.bytes.empty()?0:e.bytes[0],z=e.bytes.size()>1?e.bytes[1]:0;
    if(e.channel()){
        if([u isKindOfClass:[AVAudioUnitMIDIInstrument class]]){[(AVAudioUnitMIDIInstrument*)u sendMIDIEvent:e.status data1:a data2:z];return YES;}
        if(u.audioUnit&&MusicDeviceMIDIEvent(u.audioUnit,e.status,a,z,0)==noErr)return YES;
        AUScheduleMIDIEventBlock schedule=u.AUAudioUnit.scheduleMIDIEventBlock;if(schedule){uint8_t bytes[]={e.status,a,z};size_t len=((e.status&0xf0)==0xc0||(e.status&0xf0)==0xd0)?2:3;schedule(AUEventSampleTimeImmediate,0,len,bytes);return YES;}
    }else{
        Bytes data=e.bytes;if(e.status==0xf0)data.insert(data.begin(),0xf0);if(data.empty())return YES;
        if(u.audioUnit&&MusicDeviceSysEx(u.audioUnit,data.data(),(UInt32)data.size())==noErr)return YES;
        AUScheduleMIDIEventBlock schedule=u.AUAudioUnit.scheduleMIDIEventBlock;if(schedule){schedule(AUEventSampleTimeImmediate,0,data.size(),data.data());return YES;}
    }return NO;
}
- (void)pumpOfflineBounce:(NSTimer*)timer{
    (void)timer;OfflineBounce*b=self.offlineBounce;if(!b)return;NSError*e=nil;double deadline=NSProcessInfo.processInfo.systemUptime+.035;
    @try{do{
        while(b->next<b->events.size()&&b->events[b->next].frame<=b->written){if(![self sendOfflineEvent:b->events[b->next++]]){[self finishOfflineBounce:NO reason:@"Un Audio Unit non accetta MIDI durante il render offline"];return;}}
        int64_t remaining=b->limit-b->written;if(remaining<=0){[self finishOfflineBounce:YES reason:nil];return;}
        if(b->next<b->events.size())remaining=std::min(remaining,b->events[b->next].frame-b->written);
        AVAudioFrameCount count=(AVAudioFrameCount)std::min<int64_t>(4096,remaining);if(!count)continue;
        auto status=[self.engine renderOffline:count toBuffer:b.buffer error:&e];
        if(status==AVAudioEngineManualRenderingStatusCannotDoInCurrentContext||status==AVAudioEngineManualRenderingStatusInsufficientDataFromInputNode){if(++b->retries>2000){[self finishOfflineBounce:NO reason:@"Audio Unit non pronto per il render offline"];return;}break;}
        if(status!=AVAudioEngineManualRenderingStatusSuccess||!b.buffer.frameLength){[self finishOfflineBounce:NO reason:e.localizedDescription?:@"Render offline interrotto"];return;}
        b->retries=0;if(![b.file writeFromBuffer:b.buffer error:&e]){[self finishOfflineBounce:NO reason:e.localizedDescription?:@"Errore di scrittura del file"];return;}b->written+=b.buffer.frameLength;
    }while(NSProcessInfo.processInfo.systemUptime<deadline);
    }@catch(NSException*x){[self finishOfflineBounce:NO reason:x.reason];return;}
    double percent=100.*b->written/std::max<int64_t>(1,b->limit);self.bounceProgress.doubleValue=percent;[self message:[NSString stringWithFormat:@"Esportazione offline · %.0f%%",percent]];
}
- (void)finishOfflineBounce:(BOOL)complete reason:(NSString*)reason{
    OfflineBounce*b=self.offlineBounce;if(!b)return;[b.pump invalidate];b.pump=nil;
    @try{[self pause];[self.engine stop];if(self.engine.isInManualRenderingMode)[self.engine disableManualRenderingMode];}@catch(NSException*x){NSLog(@"Restore audio: %@",x);}
    b.file=nil;self.offlineBounce=nil;busy=NO;cursor=bounceOldCursor;if(self.sequence)self.sequence.currentPositionInBeats=cursor;
    if(self.bouncePanel){[self.window endSheet:self.bouncePanel];[self.bouncePanel orderOut:nil];self.bouncePanel=nil;self.bounceProgress=nil;}
    NSError*e=nil;NSFileManager*fm=NSFileManager.defaultManager;BOOL ok=NO;
    if(complete&&b->written>=b->limit){if([fm fileExistsAtPath:b.destination.path])ok=[fm replaceItemAtURL:b.destination withItemAtURL:b.url backupItemName:nil options:0 resultingItemURL:NULL error:&e];else ok=[fm moveItemAtURL:b.url toURL:b.destination error:&e];}
    if(!ok)[fm removeItemAtURL:b.url error:NULL];[self rebuildGraph];[self syncInspector];[self message:ok?[NSString stringWithFormat:@"%@ esportato · rendering offline",b.formatName]:reason?:e.localizedDescription?:@"Esportazione interrotta"];
}
- (void)finishBounce:(BOOL)complete {
    MixCapture*cap=self.capture;if(!cap)return;cap->armed=false;[self pause];[self.engine stop];if(bounceTap){[self.engine.mainMixerNode removeTapOnBus:0];bounceTap=NO;}cap.file=nil;
    NSURL*dest=self.bounceDestination,*source=cap.url;self.capture=nil;self.bounceDestination=nil;busy=NO;cursor=bounceOldCursor;if(self.sequence)self.sequence.currentPositionInBeats=cursor;[self syncInspector];NSError*e=nil;
    if(complete&&!cap->failed.load()&&cap->written.load()>=cap.limit){BOOL ok;if([[NSFileManager defaultManager]fileExistsAtPath:dest.path])ok=[[NSFileManager defaultManager]replaceItemAtURL:dest withItemAtURL:source backupItemName:nil options:0 resultingItemURL:NULL error:&e];else ok=[[NSFileManager defaultManager]moveItemAtURL:source toURL:dest error:&e];if(ok){[self message:@"Mix WAV a 24 bit esportato"];return;}[self message:e.localizedDescription?:@"Impossibile salvare WAV"];}
    else [self message:cap->failed.load()?@"Errore di scrittura WAV":@"Esportazione interrotta"];[[NSFileManager defaultManager]removeItemAtURL:source error:NULL];
}

