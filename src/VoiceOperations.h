- (void)clearVoiceRun{
    ++self.voiceRun;transcribing=NO;[self.speechTask cancel];self.speechTask=nil;self.speechRecognizer=nil;
    [self.transcriptionSession invalidateAndCancel];self.transcriptionSession=nil;
    if(self.voiceChunkURL)[[NSFileManager defaultManager] removeItemAtURL:self.voiceChunkURL error:NULL];
    self.voiceChunkURL=nil;self.voiceSource=nil;self.voiceParts=nil;self.voicePlain=nil;
    self.voiceButton.title=@"Riconosci voce…";self.voiceButton.enabled=YES;
}
- (void)voiceFailure:(NSString*)detail{
    [self clearVoiceRun];[self message:detail];NSAlert*a=[NSAlert new];a.messageText=@"Riconoscimento della voce non riuscito";a.informativeText=[NSString stringWithFormat:@"%@\n\nProva una voce isolata, un'altra modalità di riconoscimento o importa un testo LRC/SRT. Per la modalità Apple verifica Privacy e sicurezza > Riconoscimento vocale.",detail?:@"Errore sconosciuto"];[a addButtonWithTitle:@"OK"];[a runModal];
}
- (void)finishVoiceParts:(NSArray*)parts fallback:(NSString*)fallback clip:(AudioClip*)voice track:(NSInteger)idx generation:(NSUInteger)gen{
    NSUInteger skipped=self.voiceSkipped;[self clearVoiceRun];self.voiceSkipped=0;
    if(projectGeneration!=gen||busy||(voice&&self.clips[@(idx)]!=voice)){[self message:@"Riconoscimento terminato per una sorgente modificata · ripeti l’analisi"];return;}
    NSString*lines=alignedVoiceText(parts,working,voice,0);
    if(!lines.length){if(fallback.length){[self message:@"Nessun timestamp utile; rivedi e allinea il testo"];lines=[self suggestLines:fallback];}else{[self voiceFailure:@"Nessuna parola riconosciuta. Il riconoscimento del canto può fallire anche con una voce isolata."];return;}}
    [self.modeControl setSelectedSegment:3];[self canvasMode:self.modeControl];if(skipped)[self message:[NSString stringWithFormat:@"%lu intervalli senza parole riconosciute · verifica il testo",(unsigned long)skipped]];
    [self lyricsDialog:lines fromAI:YES];
}
- (void)transcribeVoice:(id)sender{
    (void)sender;if(transcribing){[self clearVoiceRun];[self message:@"Analisi della voce annullata"];return;}if(!loaded||busy)return;NSInteger idx=[self selectedTrack];AudioClip*voice=self.clips[@(idx)];NSURL*file=voice.url;
    if(!file){NSOpenPanel*p=[NSOpenPanel openPanel];p.allowedContentTypes=@[UTTypeAudio];p.message=@"Scegli una voce cantata isolata, allineata al progetto dall'inizio";if([p runModal]!=NSModalResponseOK)return;file=p.URL;}
    NSAlert*a=[NSAlert new];a.messageText=@"Riconosci il testo cantato";
    a.informativeText=@"La traccia viene analizzata in intervalli brevi e il testo viene associato alle battute. Scegli Mac locale (nessun invio, se supportato), Apple online (audio trasmesso ad Apple, senza chiave API) o OpenAI (chiave e costi API separati). Il canto può richiedere correzioni.";
    NSPopUpButton*lang=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(0,0,290,27) pullsDown:NO];[lang addItemsWithTitles:@[@"Italiano",@"English",@"Français",@"Español",@"Deutsch"]];a.accessoryView=lang;
    [a addButtonWithTitle:@"Mac locale"];[a addButtonWithTitle:@"Apple online"];[a addButtonWithTitle:@"OpenAI con tempi"];[a addButtonWithTitle:@"Annulla"];NSModalResponse choice=[a runModal];
    NSArray*ids=@[@"it-IT",@"en-US",@"fr-FR",@"es-ES",@"de-DE"];NSString*locale=ids[lang.indexOfSelectedItem];self.voiceSkipped=0;
    if(choice==NSAlertFirstButtonReturn||choice==NSAlertSecondButtonReturn){[self recognizeLocalVoice:file clip:voice track:idx locale:locale onDevice:choice==NSAlertFirstButtonReturn];}
    else if(choice==NSAlertThirdButtonReturn)[self recognizeRemoteVoice:file clip:voice track:idx locale:locale];
}
- (void)recognizeLocalVoice:(NSURL*)file clip:(AudioClip*)voice track:(NSInteger)idx locale:(NSString*)locale onDevice:(BOOL)onDevice{
    SFSpeechRecognizer*recognizer=[[SFSpeechRecognizer alloc]initWithLocale:[NSLocale localeWithLocaleIdentifier:locale]];
    if(!recognizer||(onDevice&&!recognizer.supportsOnDeviceRecognition)){[self voiceFailure:@"Riconoscimento locale non supportato per questa lingua su questo Mac. Se acconsenti all'invio ad Apple, prova Apple online; altrimenti usa un testo con tempi."];return;}
    NSError*e=nil;AVAudioFile*source=[[AVAudioFile alloc]initForReading:file commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:&e];if(!source||source.length<=0){[self voiceFailure:e.localizedDescription?:@"File audio vuoto o non leggibile"];return;}
    transcribing=YES;self.voiceButton.enabled=YES;self.voiceButton.title=@"Annulla analisi";NSUInteger generation=projectGeneration,run=++self.voiceRun;__weak Studio*ws=self;
    self.voiceSource=source;self.voiceNextFrame=0;self.voiceChunk=0;self.voiceChunkCount=(NSUInteger)ceil(source.length/(source.processingFormat.sampleRate*35.));self.voiceParts=[NSMutableArray array];self.voicePlain=[NSMutableArray array];self.voiceOnDevice=onDevice;self.speechRecognizer=recognizer;
    [SFSpeechRecognizer requestAuthorization:^(SFSpeechRecognizerAuthorizationStatus status){dispatch_async(dispatch_get_main_queue(),^{Studio*active=ws;if(!active||active.voiceRun!=run||!active->transcribing)return;
        if(status!=SFSpeechRecognizerAuthorizationStatusAuthorized){[active voiceFailure:@"Riconoscimento non autorizzato. Apri Impostazioni di Sistema > Privacy e sicurezza > Riconoscimento vocale e abilita Ciapò Studio."];return;}
        [active recognizeNextVoiceChunk:voice track:idx generation:generation run:run];
    });}];
}
- (void)recognizeNextVoiceChunk:(AudioClip*)voice track:(NSInteger)idx generation:(NSUInteger)generation run:(NSUInteger)run{
    if(run!=self.voiceRun||!transcribing)return;
    if(projectGeneration!=generation||(voice&&self.clips[@(idx)]!=voice)){[self clearVoiceRun];[self message:@"Progetto cambiato · ripeti l'analisi"];return;}
    if(self.voiceNextFrame>=self.voiceSource.length){NSArray*parts=[self.voiceParts copy];NSString*plain=[self.voicePlain componentsJoinedByString:@" "];[self finishVoiceParts:parts fallback:plain clip:voice track:idx generation:generation];return;}
    double rate=self.voiceSource.processingFormat.sampleRate;int64_t first=self.voiceNextFrame,frames=std::min<int64_t>(llround(rate*35.),self.voiceSource.length-first);double offset=first/rate;
    NSError*e=nil;self.voiceChunkURL=voiceAnalysisChunk(self.voiceSource,first,frames,&e);if(!self.voiceChunkURL){[self voiceFailure:e.localizedDescription?:@"Impossibile convertire il segmento vocale"];return;}
    self.voiceNextFrame+=frames;NSUInteger chunk=++self.voiceChunk;[self message:[NSString stringWithFormat:@"Analisi voce · intervallo %lu di %lu",(unsigned long)chunk,(unsigned long)self.voiceChunkCount]];
    SFSpeechURLRecognitionRequest*request=[[SFSpeechURLRecognitionRequest alloc]initWithURL:self.voiceChunkURL];request.requiresOnDeviceRecognition=self.voiceOnDevice;request.shouldReportPartialResults=YES;request.taskHint=SFSpeechRecognitionTaskHintDictation;
    __weak Studio*ws=self;__block SFSpeechRecognitionResult*partial=nil;__block BOOL finished=NO;
    self.speechTask=[self.speechRecognizer recognitionTaskWithRequest:request resultHandler:^(SFSpeechRecognitionResult*result,NSError*error){dispatch_async(dispatch_get_main_queue(),^{Studio*strong=ws;if(!strong||strong.voiceRun!=run||strong.voiceChunk!=chunk||finished)return;
        if(result)partial=result;if(!error&&!result.isFinal)return;finished=YES;
        if(error&&!partial&&error.code!=1110){[strong voiceFailure:error.localizedDescription];return;}
        if(partial.bestTranscription.formattedString.length){[strong.voicePlain addObject:partial.bestTranscription.formattedString];for(SFTranscriptionSegment*seg in partial.bestTranscription.segments)[strong.voiceParts addObject:@{@"text":seg.substring?:@"",@"start":@(offset+seg.timestamp),@"end":@(offset+seg.timestamp+seg.duration)}];}else strong.voiceSkipped++;
        [[NSFileManager defaultManager]removeItemAtURL:strong.voiceChunkURL error:NULL];strong.voiceChunkURL=nil;strong.speechTask=nil;
        dispatch_async(dispatch_get_main_queue(),^{[strong recognizeNextVoiceChunk:voice track:idx generation:generation run:run];});
    });}];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,90*NSEC_PER_SEC),dispatch_get_main_queue(),^{Studio*strong=ws;if(!strong||strong.voiceRun!=run||strong.voiceChunk!=chunk||finished)return;finished=YES;[strong voiceFailure:@"Il servizio di riconoscimento non risponde da 90 secondi. Prova un'altra modalità."];});
}
- (void)recognizeRemoteVoice:(NSURL*)file clip:(AudioClip*)voice track:(NSInteger)idx locale:(NSString*)locale{
    NSAlert*a=[NSAlert new];a.messageText=@"Inviare la voce a OpenAI?";a.informativeText=[NSString stringWithFormat:@"Verrà inviata una copia audio mono di %@, soltanto dopo conferma. Serve una chiave API con fatturazione separata. Il modello fornisce tempi di frase; la divisione delle parole in battute è stimata. La chiave non viene salvata.",voice?voice.name:file.lastPathComponent];
    NSSecureTextField*key=[[NSSecureTextField alloc]initWithFrame:NSMakeRect(0,0,390,25)];key.placeholderString=@"Chiave API OpenAI (non inserirla in chat)";a.accessoryView=key;[a addButtonWithTitle:@"Autorizza e trascrivi"];[a addButtonWithTitle:@"Annulla"];if([a runModal]!=NSAlertFirstButtonReturn)return;
    NSString*secret=[key.stringValue stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];key.stringValue=@"";if(!secret.length){[self message:@"Inserisci una chiave API valida"];return;}
    NSError*e=nil;NSURL*prepared=voiceAnalysisFile(file,&e);if(!prepared){[self message:e.localizedDescription?:@"Non riesco a preparare l’audio per l’analisi"];return;}NSData*audio=[NSData dataWithContentsOfURL:prepared];[[NSFileManager defaultManager]removeItemAtURL:prepared error:NULL];if(!audio.length||audio.length>25*1024*1024){[self message:@"Audio vuoto o troppo lungo per il servizio"];return;}
    NSString*boundary=[@"Ciapo-" stringByAppendingString:NSUUID.UUID.UUIDString];NSMutableData*body=[NSMutableData data];void(^add)(NSString*)=^(NSString*s){[body appendData:[s dataUsingEncoding:NSUTF8StringEncoding]];};
    for(NSArray*field in @[@[@"model",@"gpt-4o-transcribe-diarize"],@[@"response_format",@"diarized_json"],@[@"chunking_strategy",@"auto"],@[@"language",[[locale componentsSeparatedByString:@"-"] firstObject]]])add([NSString stringWithFormat:@"--%@\r\nContent-Disposition: form-data; name=\"%@\"\r\n\r\n%@\r\n",boundary,field[0],field[1]]);
    add([NSString stringWithFormat:@"--%@\r\nContent-Disposition: form-data; name=\"file\"; filename=\"voice.wav\"\r\nContent-Type: audio/wav\r\n\r\n",boundary]);[body appendData:audio];add([NSString stringWithFormat:@"\r\n--%@--\r\n",boundary]);
    NSMutableURLRequest*r=[NSMutableURLRequest requestWithURL:[NSURL URLWithString:@"https://api.openai.com/v1/audio/transcriptions"]];r.HTTPMethod=@"POST";[r setValue:[@"Bearer " stringByAppendingString:secret] forHTTPHeaderField:@"Authorization"];[r setValue:[@"multipart/form-data; boundary=" stringByAppendingString:boundary]forHTTPHeaderField:@"Content-Type"];r.HTTPBody=body;r.timeoutInterval=180;
    NSURLSessionConfiguration*cfg=[NSURLSessionConfiguration ephemeralSessionConfiguration];cfg.HTTPShouldSetCookies=NO;self.transcriptionSession=[NSURLSession sessionWithConfiguration:cfg];transcribing=YES;self.voiceButton.title=@"Annulla analisi";self.voiceButton.enabled=YES;NSUInteger generation=projectGeneration;NSUInteger run=++self.voiceRun;[self message:@"Riconoscimento AI con tempi in corso…"];
    __weak Studio*ws=self;NSURLSessionDataTask*t=[self.transcriptionSession dataTaskWithRequest:r completionHandler:^(NSData*d,NSURLResponse*resp,NSError*error){dispatch_async(dispatch_get_main_queue(),^{Studio*strong=ws;if(!strong||strong.voiceRun!=run||!strong->transcribing)return;[strong.transcriptionSession finishTasksAndInvalidate];strong.transcriptionSession=nil;NSInteger status=[(NSHTTPURLResponse*)resp statusCode];
        if(error||status<200||status>=300){NSDictionary*j=d?[NSJSONSerialization JSONObjectWithData:d options:0 error:NULL]:nil;NSString*detail=[j isKindOfClass:[NSDictionary class]]&&[j[@"error"] isKindOfClass:[NSDictionary class]]?j[@"error"][@"message"]:nil;
        [strong voiceFailure:error.localizedDescription?:[NSString stringWithFormat:@"HTTP %ld · %@",(long)status,detail.length?detail:@"verifica chiave e crediti"]];return;}
        NSDictionary*j=d?[NSJSONSerialization JSONObjectWithData:d options:0 error:NULL]:nil;if(![j isKindOfClass:[NSDictionary class]])j=@{};NSArray*parts=[j[@"segments"] isKindOfClass:[NSArray class]]?j[@"segments"]:@[];NSString*text=[j[@"text"] isKindOfClass:[NSString class]]?j[@"text"]:@"";[strong finishVoiceParts:parts fallback:text clip:voice track:idx generation:generation];
    });}];[t resume];
}

