// All input decisions run on the main thread. Only the Vision requests use the camera queue.
-(NSString*)currentSetup{
 if(!cameraID.length)return nil;
 CFUUIDRef display=CGDisplayCreateUUIDFromDisplayID(CGMainDisplayID());
 if(!display)return nil;
 NSString *uuid=CFBridgingRelease(CFUUIDCreateString(nullptr,display));
 CFRelease(display);
 NSSize size=NSScreen.screens.firstObject.frame.size;
 return [NSString stringWithFormat:@"%@|%@|%.0fx%.0f",cameraID,uuid,size.width,size.height];
}
-(BOOL)restoreCalibration{
 return CalibrationStore::load(profileFile,[self currentSetup],gaze,motion,model);
}
-(void)forgetCalibration:(id)sender{
 if(panel||practice||live||!hasProfile)return;
 if(![NSFileManager.defaultManager removeItemAtURL:profileFile error:nullptr]){
   eyeText.stringValue=@"Could not remove saved gaze";return;
 }
 hasProfile=NO;gaze={};motion={};model={};
 useEyes.state=NSControlStateValueOff;useEyes.enabled=NO;[self changeAim:nil];
 eyeText.stringValue=@"Saved gaze removed";
}
-(void)calibrate:(id)sender{
 if(panel||practice||live||paused)return;
 calibrating.store(true);
 previousAim=useEyes.state!=0;
 NSScreen *screen=NSScreen.screens.firstObject;
 panel=[[CalibrationWindow alloc]initWithContentRect:screen.frame styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
 panel.level=NSStatusWindowLevel;panel.backgroundColor=[NSColor colorWithWhite:.09 alpha:1];
 panel.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
 NSView *v=panel.contentView;v.wantsLayer=YES;
 marker=circle(v,13,NSColor.systemYellowColor);
 ring=[CAShapeLayer layer];ring.frame=CGRectMake(-13,-13,52,52);
 CGPathRef path=CGPathCreateWithEllipseInRect(CGRectMake(3,3,46,46),nullptr);
 ring.path=path;CGPathRelease(path);ring.fillColor=nil;ring.lineWidth=4;
 ring.strokeColor=NSColor.systemGreenColor.CGColor;ring.lineCap=kCALineCapRound;
 [marker addSublayer:ring];
 CGFloat w=v.bounds.size.width,h=v.bounds.size.height;
 hint=label(v,@"",0,0,w,20);detail=label(v,@"",0,0,w,16);
 hint.alignment=detail.alignment=NSTextAlignmentCenter;
 detail.textColor=NSColor.secondaryLabelColor;
 primary=[NSButton buttonWithTitle:@"Retry" target:self action:@selector(resultAction:)];
 secondary=[NSButton buttonWithTitle:@"Back to practice" target:self action:@selector(closeCalibration:)];
 primary.frame=NSMakeRect(w/2-180,h/2-80,175,40);
 secondary.frame=NSMakeRect(w/2+5,h/2-80,175,40);
 [v addSubview:primary];[v addSubview:secondary];
 if(sender==testGaze&&gaze.ready){
   [self clearTracking];[self clearLines];lastEye=0;eyeDot.hidden=YES;
   [self beginAccuracy];
 }else [self restartCalibration];
 [panel makeKeyAndOrderFront:nil];
}
-(void)restartCalibration{
 calibrationSetup=[self currentSetup];
 validating=NO;[self clearLines];[self clearTracking];gaze={};motion={};model={};pursuitStart=0;fine.enabled=NO;useEyes.state=NSControlStateValueOff;useEyes.enabled=NO;
 eyeDot.hidden=YES;lastEye=0;indexTarget=0;showingResult=NO;
 primary.hidden=secondary.hidden=YES;marker.hidden=NO;
 scanEyes.store(true);[self nextTarget];
}
-(void)nextTarget{
 GPPoint t=validating?Accuracy::targets[indexTarget]:Gaze::target(indexTarget);NSSize s=panel.contentView.bounds.size;
 [CATransaction begin];[CATransaction setDisableActions:YES];
 marker.position=CGPointMake(t.x*s.width,(1-t.y)*s.height);
 marker.backgroundColor=(validating?NSColor.systemCyanColor:NSColor.systemYellowColor).CGColor;ring.strokeEnd=0;
 [CATransaction commit];
 // Keep the instructions on the edge opposite the active target.
 CGFloat y=t.y>.5?s.height-46:42;
 [hint setFrameOrigin:NSMakePoint(0,y)];[detail setFrameOrigin:NSMakePoint(0,y-26)];
 hint.textColor=NSColor.labelColor;
 hint.stringValue=[NSString stringWithFormat:(validating?@"Accuracy check   •   Look at blue dot %d of 5":@"Look at dot %d of 9"),indexTarget+1];
 detail.stringValue=@"Keep your head still. The green ring fills as your eyes are tracked.   •   Esc to cancel";
 capture=TargetCapture{CACurrentMediaTime()};
}
-(void)closeCalibration:(id)sender{
 if(practice){[self togglePause:nil];return;}
 if(!panel)return;
 BOOL start=sender==secondary&&showingResult&&gaze.ready;
 if(pursuitStart){[self stopPursuitAnimation];pursuitStart=0;gaze={};model={};}
 if(!showingResult)eyeText.stringValue=validating?@"Accuracy test cancelled. Gaze calibrated.":@"Calibration cancelled. Select Calibrate gaze to retry.";
 [panel orderOut:nil];panel=nil;marker=nil;ring=nil;hint=nil;detail=nil;primary=nil;secondary=nil;
 BOOL restored=!gaze.ready&&[self restoreCalibration];
 if(restored)eyeText.stringValue=@"Previous calibration restored";
 BOOL aim=gaze.ready&&(start||previousAim||(!restored&&!validating));
 scanEyes.store(aim);calibrating.store(false);useEyes.enabled=gaze.ready;useEyes.state=aim?NSControlStateValueOn:NSControlStateValueOff;
 fine.enabled=aim;
 armedAt=CACurrentMediaTime();eyeFilter={};lastEye=0;lastFrame=0;
 [win makeKeyAndOrderFront:nil];
 if(start)[self startEyePractice:nil];
}
-(void)resultAction:(id)sender{
 if(!showingResult||!panel)return;
 if(!gaze.ready){[self restartCalibration];return;}
 [self beginAccuracy];
}
-(void)beginAccuracy{
 validating=YES;accuracy={};indexTarget=0;showingResult=NO;
 primary.hidden=secondary.hidden=YES;marker.hidden=NO;
 scanEyes.store(true);[self nextTarget];
}
-(void)startPursuitAnimation{
 // Uniform time samples preserve the exact figure-eight timing used by observe().
 // Core Animation interpolates between them without waiting for camera frames.
 NSSize size=panel.contentView.bounds.size;
 NSMutableArray *points=[NSMutableArray arrayWithCapacity:GazeModel::segments+1];
 for(int i=0;i<=GazeModel::segments;i++){
   auto t=GazeModel::path(GazeModel::duration*i/GazeModel::segments);
   [points addObject:[NSValue valueWithPoint:NSMakePoint(t.x*size.width,(1-t.y)*size.height)]];
 }
 CAKeyframeAnimation *move=[CAKeyframeAnimation animationWithKeyPath:@"position"];
 move.values=points;move.calculationMode=kCAAnimationLinear;
 move.duration=GazeModel::duration;move.repeatCount=GazeModel::passes;
 CABasicAnimation *progress=[CABasicAnimation animationWithKeyPath:@"strokeEnd"];
 progress.fromValue=@0;progress.toValue=@1;progress.duration=GazeModel::totalTime;
 progress.fillMode=kCAFillModeForwards;progress.removedOnCompletion=NO;
 move.timingFunction=progress.timingFunction=[CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionLinear];
 [CATransaction begin];[CATransaction setDisableActions:YES];
 marker.position=NSMakePoint(size.width/2,size.height/2);
 marker.backgroundColor=NSColor.systemYellowColor.CGColor;ring.strokeEnd=0;
 pursuitStart=CACurrentMediaTime();
 move.beginTime=[marker convertTime:pursuitStart+GazeModel::settling fromLayer:nil];
 progress.beginTime=[ring convertTime:pursuitStart fromLayer:nil];
 [marker addAnimation:move forKey:@"pursuit"];
 [ring addAnimation:progress forKey:@"progress"];
 [CATransaction commit];
}
-(void)stopPursuitAnimation{
 [marker removeAnimationForKey:@"pursuit"];
 [ring removeAnimationForKey:@"progress"];
}
-(void)finishCalibration:(BOOL)complete{
 if(complete&&!validating&&!pursuitStart&&motion.fit(gaze)){
   [self startPursuitAnimation];
   hint.stringValue=@"Follow the moving dot with your eyes";
   detail.stringValue=@"Two passes   •   Keep your head still   •   Esc to cancel";
   return;
 }
 if(pursuitStart){[self stopPursuitAnimation];model.fit(gaze);pursuitStart=0;}
 showingResult=YES;scanEyes.store(false);
 BOOL ok=complete&&gaze.ready;
 NSSize s=panel.contentView.bounds.size;
 marker.hidden=YES;
 [hint setFrameOrigin:NSMakePoint(0,s.height/2+48)];
 [detail setFrameOrigin:NSMakePoint(0,s.height/2+10)];
 hint.stringValue=ok?@"✓   Calibration successful":@"Calibration failed";
 hint.textColor=ok?NSColor.systemGreenColor:NSColor.systemOrangeColor;
 detail.stringValue=ok?[NSString stringWithFormat:@"%@ gaze   •   Head correction %@   •   Test accuracy before use",
   model.enabled?@"Neural":@"Linear",motion.enabled?@"on":@"off"]:
   complete?@"Gaze estimates varied too much. Keep your head still and follow each dot until it turns green.":
   [NSString stringWithFormat:@"Not enough eye samples at dot %d. Face the camera and try brighter, even lighting.",indexTarget+1];
 eyeText.stringValue=ok?@"Gaze ready  •  Yellow dot follows your eyes":@"Calibration failed. Select Calibrate gaze to retry.";
 if(ok&&!validating){
   BOOL saved=[calibrationSetup isEqual:[self currentSetup]]&&CalibrationStore::save(profileFile,calibrationSetup,gaze,motion,model);
   if(saved)hasProfile=YES;
   hint.stringValue=saved?@"✓   Calibration saved":@"Calibration ready • Could not save";
 }
 primary.title=ok?@"Start practice":@"Retry calibration";
 primary.hidden=NO;secondary.hidden=NO;
 if(validating){
   hint.stringValue=ok?@"Accuracy check complete":@"Accuracy check incomplete";
   if(ok){
     NSString *result=[NSString stringWithFormat:@"Mean %.1f pt   •   Worst %.1f pt   •   %d/5 within 22 pt",accuracy.mean(),accuracy.worst,accuracy.inside];
     eyeText.stringValue=result;
     detail.stringValue=[NSString stringWithFormat:@"%@   •   %.1f%% of screen diagonal on average",result,100*accuracy.mean()/hypot(s.width,s.height)];
   }else eyeText.stringValue=@"Gaze calibrated. Accuracy check incomplete.";
 }
 if(gaze.ready){
   primary.title=validating?@"Retest accuracy":@"Test accuracy";
   secondary.title=@"Start practice";
 }
}
-(void)calibrationTick{
 if(CGEventSourceKeyState(kCGEventSourceStateCombinedSessionState,53)){
   [self closeCalibration:nil];return;
 }
 if(showingResult)return;
 double now=CACurrentMediaTime();
 if(pursuitStart){
   double elapsed=now-pursuitStart;
   if(elapsed>=GazeModel::totalTime){[self finishCalibration:YES];return;}
   NSString *message=elapsed<GazeModel::settling+GazeModel::duration?
     @"Pass 1 of 2   •   Learning   •   Esc to cancel":@"Pass 2 of 2   •   Checking accuracy   •   Esc to cancel";
   if(![detail.stringValue isEqualToString:message])detail.stringValue=message;
   return;
 }
 if(capture.saved){
   if(now-capture.saved>=TargetCapture::feedback){
     if(++indexTarget==(validating?Accuracy::total:9))[self finishCalibration:YES];else [self nextTarget];
   }
 }else if(capture.expired(now))[self finishCalibration:NO];
 else if(now-capture.start>=TargetCapture::settle){
   BOOL tracking=capture.previous&&now-capture.previous<.4;
   detail.stringValue=tracking?@"Eyes detected. Keep looking until the dot turns green.   •   Esc to cancel":
     @"Waiting for both eyes. Face the camera in even light.   •   Esc to cancel";
 }
}
-(void)eyeSample:(GPPoint)p angles:(GPPoint)angles hasPose:(BOOL)hasPose valid:(BOOL)ok time:(double)now{
 if(motion.enabled){
   if(!hasPose)ok=NO;
   else p=motion.correct(p,angles);
 }
 if(panel){
   if(pursuitStart){
     if(ok)model.observe(now-pursuitStart,gaze.predict(p));
     return;
   }
   if(showingResult||capture.saved||indexTarget>=9)return;
   int prior=capture.count;
   bool done=capture.feed(p,ok,now);
   if(!validating&&hasPose&&capture.count>prior)motion.add(indexTarget,p,angles);
   if(validating&&capture.count>prior){
     NSSize size=panel.contentView.bounds.size;
     accuracy.sample(model.predict(gaze.predict(p)),size.width,size.height,now);
   }
   ring.strokeEnd=capture.progress();
   if(done){
     capture.saved=CACurrentMediaTime();
     if(validating)accuracy.finish();else gaze.samples[indexTarget]=capture.average();
     marker.backgroundColor=NSColor.systemGreenColor.CGColor;
     hint.stringValue=[NSString stringWithFormat:(validating?@"✓   Dot %d of 5 measured":@"✓   Dot %d of 9 captured"),indexTarget+1];
     detail.stringValue=indexTarget==(validating?4:8)?@"Checking results…":@"Next dot coming up";
   }
   return;
 }
 if(!gaze.ready||!useEyes.state||!ok){
   // Keep only a visual reference during a blink. Input must stop immediately.
   lastEye=0;
   eyeDot.hidden=!gaze.ready||!useEyes.state||!eyeFilter.recentFixation(now);
   eyeDot.opacity=.35;
   return;
 }
 look=eyeFilter.update(model.predict(gaze.predict(p)),now);
 lastEye=now;eyeDot.hidden=NO;
 [CATransaction begin];[CATransaction setDisableActions:YES];
 eyeDot.opacity=1;eyeDot.position=CGPointMake(look.x*board.bounds.size.width,(1-look.y)*board.bounds.size.height);[CATransaction commit];
}
-(void)clickAt:(GPPoint)p right:(BOOL)right{
 if(!live||paused||panel||tracker.held)return;
 CGRect rect=CGDisplayBounds(CGMainDisplayID());
 CGPoint loc=CGPointMake(p.x*(rect.size.width-1),p.y*(rect.size.height-1));
 for(int i=0;i<2;i++){
   CGEventType type=right?(i?kCGEventRightMouseUp:kCGEventRightMouseDown):(i?kCGEventLeftMouseUp:kCGEventLeftMouseDown);
   CGEventRef ev=CGEventCreateMouseEvent(NULL,type,loc,right?kCGMouseButtonRight:kCGMouseButtonLeft);
   if(ev){CGEventPost(kCGHIDEventTap,ev);CFRelease(ev);}
 }
}
-(void)command:(NSString*)cmd{
 if(panel)return;
 if([cmd isEqual:@"unknown"]){voiceText.stringValue=@"No command recognized. Try again.";return;}
 if([cmd isEqual:@"pause"]||[cmd isEqual:@"resume"]||[cmd isEqual:@"practice mode"]){
   if(([cmd isEqual:@"pause"]&&!paused)||([cmd isEqual:@"resume"]&&paused))[self togglePause:nil];
   if([cmd isEqual:@"practice mode"]&&live)[self toggleMode:nil];
   voiceText.stringValue=[@"Heard “" stringByAppendingFormat:@"%@”",cmd];return;
 }
 if(paused||tracker.held){voiceText.stringValue=@"Paused or dragging. Command ignored.";return;}
 voiceText.stringValue=[NSString stringWithFormat:@"%@  •  %@",live?@"Voice":@"Practice",cmd];
 if([cmd isEqual:@"scroll up"]||[cmd isEqual:@"scroll down"]){
   [self handle:GPEvent{GPScroll,tracker.cursor,[cmd isEqual:@"scroll up"]?250:-250}];return;
 }
 if(!live)return;
 if([cmd isEqual:@"open safari"]||[cmd isEqual:@"open finder"]){
   NSWorkspace *ws=NSWorkspace.sharedWorkspace;
   NSURL *app=[ws URLForApplicationWithBundleIdentifier:[cmd isEqual:@"open safari"]?@"com.apple.Safari":@"com.apple.finder"];
   if(app)[ws openApplicationAtURL:app configuration:[NSWorkspaceOpenConfiguration configuration] completionHandler:nil];
 }else if([cmd isEqual:@"click"]||[cmd isEqual:@"right click"]){
   if(useEyes.state&&lastEye&&CACurrentMediaTime()-lastEye<.25&&(!fine.state||tracker.ready))[self clickAt:(fine.state?tracker.cursor:look) right:[cmd hasPrefix:@"right"]];
   else if(!useEyes.state&&tracker.ready&&tracker.lastReliable==lastFrame&&CACurrentMediaTime()-lastFrame<.25)[self clickAt:tracker.cursor right:[cmd hasPrefix:@"right"]];
   else voiceText.stringValue=@"No tracked pointer. Click ignored.";
 }
}
-(void)listen:(id)sender{
 talk.enabled=NO;
 [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL granted){
   dispatch_async(dispatch_get_main_queue(),^{
     if(!granted){self->voiceText.stringValue=@"Allow microphone access in Privacy & Security.";self->talk.enabled=YES;return;}
     [self recordCommand];
   });
 }];
}
-(void)recordCommand{
 NSURL *file=[NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:[NSUUID.UUID.UUIDString stringByAppendingString:@".wav"]]];
 NSDictionary *format=@{AVFormatIDKey:@(kAudioFormatLinearPCM),AVSampleRateKey:@16000,AVNumberOfChannelsKey:@1,AVLinearPCMBitDepthKey:@16,AVLinearPCMIsFloatKey:@NO};
 recorder=[[AVAudioRecorder alloc]initWithURL:file settings:format error:nullptr];
 if(![recorder recordForDuration:3]){
   [recorder deleteRecording];voiceText.stringValue=@"Microphone unavailable.";talk.enabled=YES;return;
 }
 voiceText.stringValue=@"Listening for 3 seconds…";double generation=armedAt,started=CACurrentMediaTime();
 dispatch_after(dispatch_time(DISPATCH_TIME_NOW,3100*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
   [self->recorder stop];self->voiceText.stringValue=@"Transcribing locally…";
   NSString *dir=NSBundle.mainBundle.bundlePath.stringByDeletingLastPathComponent;
   NSTask *task=[NSTask new];task.executableURL=[NSURL fileURLWithPath:[dir.stringByDeletingLastPathComponent stringByAppendingPathComponent:@".venv/bin/python"]];
   task.arguments=@[[dir stringByAppendingPathComponent:@"voice.py"],file.path];
   NSPipe *out=[NSPipe pipe];task.standardOutput=out;
   dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{
     BOOL ran=[task launchAndReturnError:nullptr];
     if(ran){
       dispatch_after(dispatch_time(DISPATCH_TIME_NOW,12*NSEC_PER_SEC),dispatch_get_main_queue(),^{
         if(task.running)[task terminate];
       });
       [task waitUntilExit];
     }
     [[NSFileManager defaultManager]removeItemAtURL:file error:nullptr];
     NSString *cmd=ran&&task.terminationStatus==0?[[[NSString alloc]initWithData:out.fileHandleForReading.readDataToEndOfFile encoding:NSUTF8StringEncoding]stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet]:nil;
     dispatch_async(dispatch_get_main_queue(),^{
       self->talk.enabled=YES;
       if(!cmd.length)self->voiceText.stringValue=@"Whisper unavailable. Check the local environment.";
       else if(CACurrentMediaTime()-started>10)self->voiceText.stringValue=@"Command expired. Please try again.";
       else if(generation!=self->armedAt||self->panel)self->voiceText.stringValue=@"Mode changed. Command ignored.";
       else [self command:cmd];
     });
   });
 });
}
