// Each FX menu is bound to the channel index, independently of selection.
- (void)rowFX:(NSButton*)sender{
    NSInteger i=sender.tag;ChannelStrip*s=self.strips[@(i)];if(!s||busy)return;
    NSMenu*m=[NSMenu new];auto add=[&](NSMenu*menu,NSString*title,NSInteger slot,NSInteger action,BOOL enabled){
        NSMenuItem*item=[[NSMenuItem alloc]initWithTitle:title action:@selector(fxMenuAction:) keyEquivalent:@""];
        item.target=self;item.enabled=enabled;item.representedObject=@[@(i),@(slot),@(action)];[menu addItem:item];return item;};
    m.autoenablesItems=NO;add(m,@"Aggiungi equalizzatore a 3 bande",-1,0,YES);add(m,@"Aggiungi compressore",-2,0,YES);
    NSMenuItem*plugins=[[NSMenuItem alloc]initWithTitle:@"Aggiungi Audio Unit…" action:NULL keyEquivalent:@""];NSMenu*sub=[NSMenu new];sub.autoenablesItems=NO;
    for(NSUInteger j=0;j<self.effects.count;j++)add(sub,self.effectNames[j],j,0,YES);plugins.submenu=sub;[m addItem:plugins];
    if(s.insert||s.eqOn||s.compOn||s.fx.count)[m addItem:[NSMenuItem separatorItem]];
    if(s.eqOn)add(m,@"EQ precedente · apri",-3,1,YES);if(s.compOn)add(m,@"Compressore precedente · apri",-4,1,YES);
    if(s.insert)add(m,@"Insert precedente · apri",-5,1,YES);
    for(NSUInteger j=0;j<s.fx.count;j++){
        AVAudioUnit*u=s.fx[j];BOOL enabled=s.fxEnabled[j].boolValue;
        NSMenuItem*slot=[[NSMenuItem alloc]initWithTitle:[NSString stringWithFormat:@"%lu. %@%@",(unsigned long)j+1,u.name?:@"Effetto",enabled?@"":@" · bypass"] action:NULL keyEquivalent:@""];
        NSMenu*ops=[NSMenu new];ops.autoenablesItems=NO;add(ops,@"Apri parametri",j,1,YES);add(ops,enabled?@"Bypass":@"Attiva",j,2,YES);add(ops,@"Sposta prima",j,3,j>0);add(ops,@"Sposta dopo",j,4,j+1<s.fx.count);add(ops,@"Rimuovi",j,5,YES);slot.submenu=ops;[m addItem:slot];
    }
    [m popUpMenuPositioningItem:nil atLocation:NSMakePoint(0,0) inView:sender];
}
- (void)fxMenuAction:(NSMenuItem*)item{
    NSArray*r=item.representedObject;if(r.count!=3||busy)return;NSInteger i=[r[0] integerValue],j=[r[1] integerValue],action=[r[2] integerValue];ChannelStrip*s=self.strips[@(i)];if(!s)return;
    if(action==0){[self addFXAt:i choice:j];return;}
    if(j<0){if(action==1)[self openUnit:j==-3?s.eq:j==-4?s.compressor:s.insert track:i];return;}
    if(j>=(NSInteger)s.fx.count)return;AVAudioUnit*u=s.fx[j];
    if(action==1){[self openUnit:u track:i];return;}
    if(action==2){s.fxEnabled[j]=@(!s.fxEnabled[j].boolValue);@try{u.AUAudioUnit.shouldBypassEffect=!s.fxEnabled[j].boolValue;}@catch(NSException*x){[self message:x.reason];}[self reloadTrackRows];return;}
    NSArray*old=[s.fx copy],*oldEnabled=[s.fxEnabled copy];BOOL resume=transportRunning;
    [self pause];[self.engine stop];
    if(action==5){NSString*k=[NSString stringWithFormat:@"AU-%ld-%p",(long)i,u];[self.pluginWindows[k] close];[self.pluginWindows removeObjectForKey:k];[self.factories removeObjectForKey:k];if([self.engine.attachedNodes containsObject:u])[self.engine detachNode:u];[s.fx removeObjectAtIndex:j];[s.fxEnabled removeObjectAtIndex:j];}
    else {NSInteger dest=j+(action==3?-1:1);if(dest>=0&&dest<(NSInteger)s.fx.count){[s.fx exchangeObjectAtIndex:j withObjectAtIndex:dest];[s.fxEnabled exchangeObjectAtIndex:j withObjectAtIndex:dest];}}
    [self rebuildGraph];if(!sequenceValid){s.fx=[old mutableCopy];s.fxEnabled=[oldEnabled mutableCopy];[self rebuildGraph];}
    [self reloadTrackRows];if(resume&&sequenceValid)[self startPlayback];
}
- (void)acceptFX:(AVAudioUnit*)u track:(NSInteger)i {
    ChannelStrip*s=self.strips[@(i)];if(!s||!u)return;BOOL resume=transportRunning;
    [s.fx addObject:u];[s.fxEnabled addObject:@YES];[self rebuildGraph];
    if(!sequenceValid){[s.fx removeLastObject];[s.fxEnabled removeLastObject];if([self.engine.attachedNodes containsObject:u])[self.engine detachNode:u];[self rebuildGraph];if(resume&&sequenceValid)[self startPlayback];[self message:@"Audio Unit incompatibile con questa catena · non aggiunto"];return;}
    if(resume)[self startPlayback];[self reloadTrackRows];[self message:[NSString stringWithFormat:@"%@ · %@ aggiunto",(trackName(working,i)),u.name?:@"Effetto"]];
}
- (void)addFXAt:(NSInteger)i choice:(NSInteger)choice{
    if(busy||!self.strips[@(i)])return;
    if(choice==-1){
        AVAudioUnitEQ*q=[[AVAudioUnitEQ alloc]initWithNumberOfBands:3];q.bands[0].filterType=AVAudioUnitEQFilterTypeLowShelf;q.bands[0].frequency=110;
        q.bands[1].filterType=AVAudioUnitEQFilterTypeParametric;q.bands[1].frequency=1000;q.bands[1].bandwidth=1.5;
        q.bands[2].filterType=AVAudioUnitEQFilterTypeHighShelf;q.bands[2].frequency=8000;for(AVAudioUnitEQFilterParameters*b in q.bands)b.bypass=NO;[self acceptFX:q track:i];return;
    }
    if(choice==-2){AVAudioUnitEffect*u=newCompressor();if(u){setParam(u,kDynamicsProcessorParam_Threshold,-18);setParam(u,kDynamicsProcessorParam_HeadRoom,5);[self acceptFX:u track:i];}else [self message:@"Compressore Apple non disponibile"];return;}
    if(choice<0||choice>=(NSInteger)self.effects.count)return;AudioComponentDescription d;[self.effects[choice] getValue:&d size:sizeof(d)];
    busy=YES;[self syncInspector];[self message:@"Caricamento Audio Unit… · riproduzione mantenuta"];
    [AVAudioUnit instantiateWithComponentDescription:d options:(AudioComponentInstantiationOptions)0 completionHandler:^(AVAudioUnit*u,NSError*e){dispatch_async(dispatch_get_main_queue(),^{self->busy=NO;if(u)[self acceptFX:u track:i];else{[self syncInspector];[self message:e.localizedDescription?:@"Audio Unit non caricato"];}});}];
}
