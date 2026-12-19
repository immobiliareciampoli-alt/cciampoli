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
- (void)exportMix:(id)sender {
    (void)sender;if(!loaded||!sequenceValid||busy)return;[self pause];double duration=TempoClock(working).seconds((double)working.end()/working.ppq);if(duration<=0||duration>7200){[self message:@"La durata del progetto non è esportabile"];return;}
    NSSavePanel*p=[NSSavePanel savePanel];p.allowedContentTypes=@[[UTType typeWithFilenameExtension:@"wav"]?:UTTypeAudio];p.nameFieldStringValue=[NSString stringWithFormat:@"%@ - Mix.wav",self.sourceURL.lastPathComponent.stringByDeletingPathExtension?:@"Ciapò"];p.message=@"Esporta il master in WAV PCM 24 bit in tempo reale, con due secondi di coda effetti";if([p runModal]!=NSModalResponseOK)return;
    NSError*e=nil;if(!self.engine.isRunning&&![self.engine startAndReturnError:&e]){[self message:e.localizedDescription];return;}AVAudioFormat*fmt=[self.engine.mainMixerNode outputFormatForBus:0];if(fmt.sampleRate<=0||fmt.channelCount==0){[self message:@"Uscita audio non disponibile"];return;}
    NSURL*temp=[p.URL.URLByDeletingLastPathComponent URLByAppendingPathComponent:[NSString stringWithFormat:@".ciapo-%@.wav",NSUUID.UUID.UUIDString]];MixCapture*cap=[[MixCapture alloc]initWithURL:temp format:fmt duration:duration+2 error:&e];if(!cap){[self message:e.localizedDescription?:@"Impossibile creare WAV"];return;}
    self.capture=cap;self.bounceDestination=p.URL;bounceOldCursor=cursor;cursor=0;cap->written=0;cap->failed=false;
    @try{[self.engine.mainMixerNode installTapOnBus:0 bufferSize:4096 format:fmt block:^(AVAudioPCMBuffer*b,AVAudioTime*t){(void)t;if(cap->armed.load()) [cap consume:b];}];bounceTap=YES;}@catch(NSException*x){self.capture=nil;[[NSFileManager defaultManager]removeItemAtURL:temp error:NULL];[self message:x.reason];return;}
    [self startPlayback];if(!transportRunning){[self finishBounce:NO];return;}cap->armed=true;busy=YES;[self syncInspector];[self message:@"Esportazione WAV in tempo reale · Stop per annullare"];
}
- (void)finishBounce:(BOOL)complete {
    MixCapture*cap=self.capture;if(!cap)return;cap->armed=false;[self pause];[self.engine stop];if(bounceTap){[self.engine.mainMixerNode removeTapOnBus:0];bounceTap=NO;}cap.file=nil;
    NSURL*dest=self.bounceDestination,*source=cap.url;self.capture=nil;self.bounceDestination=nil;busy=NO;cursor=bounceOldCursor;if(self.sequence)self.sequence.currentPositionInBeats=cursor;[self syncInspector];NSError*e=nil;
    if(complete&&!cap->failed.load()&&cap->written.load()>=cap.limit){BOOL ok;if([[NSFileManager defaultManager]fileExistsAtPath:dest.path])ok=[[NSFileManager defaultManager]replaceItemAtURL:dest withItemAtURL:source backupItemName:nil options:0 resultingItemURL:NULL error:&e];else ok=[[NSFileManager defaultManager]moveItemAtURL:source toURL:dest error:&e];if(ok){[self message:@"Mix WAV a 24 bit esportato"];return;}[self message:e.localizedDescription?:@"Impossibile salvare WAV"];}
    else [self message:cap->failed.load()?@"Errore di scrittura WAV":@"Esportazione interrotta"];[[NSFileManager defaultManager]removeItemAtURL:source error:NULL];
}
