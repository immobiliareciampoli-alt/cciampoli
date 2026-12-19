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
- (void)tempoDialog:(id)sender {
    (void)sender;if(!loaded||busy){[self message:@"Apri o crea prima un progetto"];return;}NSInteger i=[self selectedTrack];AudioClip*c=self.clips[@(i)];double old=60000000./working.tempoAt(0);
    BOOL resume=transportRunning;[self pause];ciapo::tempo::Estimate estimate;if(c){NSError*e=nil;estimate=estimateAudioTempo(c,&e);}
    NSAlert*a=[NSAlert new];a.messageText=@"Tempo del progetto";a.informativeText=c?(estimate.bpm>0?[NSString stringWithFormat:@"Tempo stimato della traccia: %.1f BPM. Ascolta il click e correggi se necessario (possibili metà/doppio tempo). Cambiare il tempo della griglia non cambia la velocità dell’audio.",estimate.bpm]:@"Tempo audio non rilevato con sufficiente attendibilità. Inserisci manualmente i BPM. Cambiare la griglia non modifica la velocità dell’audio."):@"Modifica il tempo iniziale. Le variazioni di tempo del MIDI vengono scalate mantenendo proporzioni, battute e note.";
    NSView*v=[[NSView alloc]initWithFrame:NSMakeRect(0,0,350,68)];NSTextField*bpm=[[NSTextField alloc]initWithFrame:NSMakeRect(150,33,195,26)];bpm.stringValue=[NSString stringWithFormat:@"%.2f",estimate.bpm>0?estimate.bpm:old];[v addSubview:bpm];[v addSubview:label(@"Nuovo BPM",NSMakeRect(0,35,145,22),13,[NSColor labelColor])];[v addSubview:label([NSString stringWithFormat:@"Tempo iniziale: %.1f BPM",old],NSMakeRect(0,4,345,22),12,[NSColor secondaryLabelColor])];a.accessoryView=v;[a addButtonWithTitle:@"Applica tempo"];[a addButtonWithTitle:@"Annulla"];if([a runModal]!=NSAlertFirstButtonReturn){if(resume&&sequenceValid)[self startPlayback];return;}
    double n=0;NSScanner*scan=[NSScanner scannerWithString:[bpm.stringValue stringByReplacingOccurrencesOfString:@"," withString:@"."]];if(![scan scanDouble:&n]||!scan.isAtEnd){[self message:@"BPM non validi"];if(resume&&sequenceValid)[self startPlayback];return;}try{Midi next=working;ciapo::tempo::scale(next,n);[self rememberEdit];working=std::move(next);[self updateAudioEnds];[self rebuildSequence];[self reloadTrackRows];[self message:[NSString stringWithFormat:@"Tempo iniziale %.2f BPM · griglia e MIDI aggiornati · ⌘Z annulla",n]];}catch(const std::exception&e){[self message:ns(e.what())];}if(resume&&sequenceValid)[self startPlayback];
}
