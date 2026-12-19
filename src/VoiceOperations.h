- (void)finishVoiceParts:(NSArray*)parts fallback:(NSString*)fallback clip:(AudioClip*)voice track:(NSInteger)idx generation:(NSUInteger)gen{
    transcribing=NO;self.voiceButton.enabled=YES;self.speechTask=nil;self.speechRecognizer=nil;
    if(projectGeneration!=gen||busy||(voice&&self.clips[@(idx)]!=voice)){[self message:@"Riconoscimento terminato per una sorgente modificata · ripeti l’analisi"];return;}
    NSString*lines=alignedVoiceText(parts,working,voice,0);
    if(!lines.length){if(fallback.length){[self message:@"Nessun timestamp utile; rivedi e allinea il testo"];lines=[self suggestLines:fallback];}else{[self message:@"Nessuna parola riconosciuta nella durata del progetto"];return;}}
    [self.modeControl setSelectedSegment:3];[self canvasMode:self.modeControl];[self lyricsDialog:lines fromAI:YES];
}
- (void)transcribeVoice:(id)sender{
    (void)sender;if(!loaded||transcribing||busy)return;NSInteger idx=[self selectedTrack];AudioClip*voice=self.clips[@(idx)];NSURL*file=voice.url;
    if(!file){NSOpenPanel*p=[NSOpenPanel openPanel];p.allowedContentTypes=@[UTTypeAudio];p.message=@"Scegli una voce cantata isolata, allineata al progetto dall'inizio";if([p runModal]!=NSModalResponseOK)return;file=p.URL;}
    NSAlert*a=[NSAlert new];a.messageText=@"Riconosci il testo cantato e allinealo alle battute";
    a.informativeText=@"Usa preferibilmente una voce isolata. Il risultato è una proposta modificabile, non una trascrizione perfetta. Il riconoscimento su Mac resta locale se supportato; OpenAI richiede una chiave API e invia l’audio con conferma.";
    NSPopUpButton*lang=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(0,0,290,27) pullsDown:NO];[lang addItemsWithTitles:@[@"Italiano",@"English",@"Français",@"Español",@"Deutsch"]];a.accessoryView=lang;
    [a addButtonWithTitle:@"Su Mac"];[a addButtonWithTitle:@"OpenAI con tempi"];[a addButtonWithTitle:@"Annulla"];NSModalResponse choice=[a runModal];if(choice==NSAlertThirdButtonReturn)return;
    if(choice==NSAlertFirstButtonReturn){NSArray*ids=@[@"it-IT",@"en-US",@"fr-FR",@"es-ES",@"de-DE"];[self recognizeLocalVoice:file clip:voice track:idx locale:ids[lang.indexOfSelectedItem]];}
    else [self recognizeRemoteVoice:file clip:voice track:idx];
}
- (void)recognizeLocalVoice:(NSURL*)file clip:(AudioClip*)voice track:(NSInteger)idx locale:(NSString*)locale{
    SFSpeechRecognizer*recognizer=[[SFSpeechRecognizer alloc]initWithLocale:[NSLocale localeWithLocaleIdentifier:locale]];
    if(!recognizer||!recognizer.supportsOnDeviceRecognition){[self message:@"Riconoscimento locale non supportato per questa lingua/Mac · usa OpenAI con tempi"];return;}
    transcribing=YES;self.voiceButton.enabled=NO;NSUInteger generation=projectGeneration;__weak Studio*ws=self;
    [SFSpeechRecognizer requestAuthorization:^(SFSpeechRecognizerAuthorizationStatus status){dispatch_async(dispatch_get_main_queue(),^{Studio*active=ws;if(!active)return;
        if(status!=SFSpeechRecognizerAuthorizationStatusAuthorized||active->projectGeneration!=generation){active->transcribing=NO;active.voiceButton.enabled=YES;[active message:@"Riconoscimento vocale non autorizzato o progetto cambiato"];return;}
        active.speechRecognizer=recognizer;SFSpeechURLRecognitionRequest*request=[[SFSpeechURLRecognitionRequest alloc]initWithURL:file];request.requiresOnDeviceRecognition=YES;request.shouldReportPartialResults=NO;request.taskHint=SFSpeechRecognitionTaskHintDictation;[active message:@"Riconoscimento locale della voce in corso…"];
        active.speechTask=[recognizer recognitionTaskWithRequest:request resultHandler:^(SFSpeechRecognitionResult*result,NSError*error){dispatch_async(dispatch_get_main_queue(),^{Studio*strong=ws;if(!strong||!strong->transcribing)return;if(error){strong->transcribing=NO;strong.voiceButton.enabled=YES;strong.speechRecognizer=nil;strong.speechTask=nil;[strong message:[NSString stringWithFormat:@"Riconoscimento locale non riuscito: %@ · prova OpenAI",error.localizedDescription]];return;}if(!result.isFinal)return;NSMutableArray*parts=[NSMutableArray array];for(SFTranscriptionSegment*seg in result.bestTranscription.segments)[parts addObject:@{@"text":seg.substring?:@"",@"start":@(seg.timestamp),@"end":@(seg.timestamp+seg.duration)}];[strong finishVoiceParts:parts fallback:result.bestTranscription.formattedString clip:voice track:idx generation:generation];});}];
    });}];
}
- (void)recognizeRemoteVoice:(NSURL*)file clip:(AudioClip*)voice track:(NSInteger)idx{
    NSAlert*a=[NSAlert new];a.messageText=@"Inviare la voce a OpenAI?";a.informativeText=[NSString stringWithFormat:@"Verrà inviata una copia audio mono di %@, soltanto dopo conferma. Serve una chiave API con fatturazione separata. Il modello fornisce tempi di frase; la divisione delle parole in battute è stimata. La chiave non viene salvata.",voice?voice.name:file.lastPathComponent];
    NSSecureTextField*key=[[NSSecureTextField alloc]initWithFrame:NSMakeRect(0,0,390,25)];key.placeholderString=@"Chiave API OpenAI (non inserirla in chat)";a.accessoryView=key;[a addButtonWithTitle:@"Autorizza e trascrivi"];[a addButtonWithTitle:@"Annulla"];if([a runModal]!=NSAlertFirstButtonReturn)return;
    NSString*secret=[key.stringValue stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];key.stringValue=@"";if(!secret.length){[self message:@"Inserisci una chiave API valida"];return;}
    NSError*e=nil;NSURL*prepared=voiceAnalysisFile(file,&e);if(!prepared){[self message:e.localizedDescription?:@"Non riesco a preparare l’audio per l’analisi"];return;}NSData*audio=[NSData dataWithContentsOfURL:prepared];[[NSFileManager defaultManager]removeItemAtURL:prepared error:NULL];if(!audio.length||audio.length>25*1024*1024){[self message:@"Audio vuoto o troppo lungo per il servizio"];return;}
    NSString*boundary=[@"Ciapo-" stringByAppendingString:NSUUID.UUID.UUIDString];NSMutableData*body=[NSMutableData data];void(^add)(NSString*)=^(NSString*s){[body appendData:[s dataUsingEncoding:NSUTF8StringEncoding]];};
    for(NSArray*field in @[@[@"model",@"gpt-4o-transcribe-diarize"],@[@"response_format",@"diarized_json"],@[@"chunking_strategy",@"auto"]])add([NSString stringWithFormat:@"--%@\r\nContent-Disposition: form-data; name=\"%@\"\r\n\r\n%@\r\n",boundary,field[0],field[1]]);
    add([NSString stringWithFormat:@"--%@\r\nContent-Disposition: form-data; name=\"file\"; filename=\"voice.wav\"\r\nContent-Type: audio/wav\r\n\r\n",boundary]);[body appendData:audio];add([NSString stringWithFormat:@"\r\n--%@--\r\n",boundary]);
    NSMutableURLRequest*r=[NSMutableURLRequest requestWithURL:[NSURL URLWithString:@"https://api.openai.com/v1/audio/transcriptions"]];r.HTTPMethod=@"POST";[r setValue:[@"Bearer " stringByAppendingString:secret] forHTTPHeaderField:@"Authorization"];[r setValue:[@"multipart/form-data; boundary=" stringByAppendingString:boundary]forHTTPHeaderField:@"Content-Type"];r.HTTPBody=body;r.timeoutInterval=180;
    NSURLSessionConfiguration*cfg=[NSURLSessionConfiguration ephemeralSessionConfiguration];cfg.HTTPShouldSetCookies=NO;self.transcriptionSession=[NSURLSession sessionWithConfiguration:cfg];transcribing=YES;self.voiceButton.enabled=NO;NSUInteger generation=projectGeneration;[self message:@"Riconoscimento AI con tempi in corso…"];
    __weak Studio*ws=self;NSURLSessionDataTask*t=[self.transcriptionSession dataTaskWithRequest:r completionHandler:^(NSData*d,NSURLResponse*resp,NSError*error){dispatch_async(dispatch_get_main_queue(),^{Studio*strong=ws;if(!strong)return;[strong.transcriptionSession finishTasksAndInvalidate];strong.transcriptionSession=nil;NSInteger status=[(NSHTTPURLResponse*)resp statusCode];
        if(error||status<200||status>=300){strong->transcribing=NO;strong.voiceButton.enabled=YES;[strong message:error.localizedDescription?:[NSString stringWithFormat:@"Trascrizione non riuscita (HTTP %ld) · verifica chiave e crediti",(long)status]];return;}
        NSDictionary*j=d?[NSJSONSerialization JSONObjectWithData:d options:0 error:NULL]:nil;if(![j isKindOfClass:[NSDictionary class]])j=@{};NSArray*parts=[j[@"segments"] isKindOfClass:[NSArray class]]?j[@"segments"]:@[];NSString*text=[j[@"text"] isKindOfClass:[NSString class]]?j[@"text"]:@"";[strong finishVoiceParts:parts fallback:text clip:voice track:idx generation:generation];
    });}];[t resume];
}
