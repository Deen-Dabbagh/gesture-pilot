// Reuse the preview connection, landmarks and normalized practice coordinates.
-(void)startEyePractice:(id)sender{
 if(practice||panel||paused||live||!gaze.ready)return;
 useEyes.state=NSControlStateValueOn;
 [self changeAim:nil];
 armedAt=CACurrentMediaTime();lastFrame=0;poses={};
 NSScreen *screen=NSScreen.screens.firstObject;
 practice=[[CalibrationWindow alloc]initWithContentRect:screen.frame styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
 practice.level=NSStatusWindowLevel;
 practice.collectionBehavior=NSWindowCollectionBehaviorFullScreenAuxiliary;
 practice.appearance=win.appearance;
 practice.hidesOnDeactivate=YES;
 NSView *v=practice.contentView;
 [v addSubview:board];[v addSubview:cam];[v addSubview:overlay];
 cam.layer.cornerRadius=overlay.layer.cornerRadius=12;
 cam.layer.masksToBounds=overlay.layer.masksToBounds=YES;
 practiceInfo=label(v,@"",24,0,500,14);
 practiceInfo.textColor=NSColor.whiteColor;
 leavePractice=[NSButton buttonWithTitle:@"Exit practice" target:self action:@selector(endEyePractice:)];
 [v addSubview:leavePractice];
 [self layoutTracking];
 [self updatePractice];
 [practice makeKeyAndOrderFront:nil];
}
-(void)updatePractice{
 if(!practice)return;
 practiceInfo.stringValue=[NSString stringWithFormat:@"Eye practice    •    %d hits    •    %@",hits,
    !lastEye?@"Face the camera":fine.state?@"Raise hand to adjust, pinch to click":@"Look at the target and pinch"];
 // Let the pointer remain visible when looking through the inset.
 NSRect inset=NSInsetRect(cam.frame,-15,-15);
 BOOL near=(!eyeDot.hidden&&NSPointInRect(eyeDot.position,inset))||
           (!handCursor.hidden&&NSPointInRect(handCursor.position,inset));
 cam.alphaValue=overlay.alphaValue=near?.20:1;
}
-(void)endEyePractice:(id)sender{
 if(!practice)return;
 [self clearTracking];lastEye=lastFrame=0;eyeDot.hidden=YES;poses={};
 armedAt=CACurrentMediaTime();
 for(NSView *view in @[board,cam,overlay])[win.contentView addSubview:view];
 cam.alphaValue=overlay.alphaValue=1;
 cam.layer.cornerRadius=overlay.layer.cornerRadius=0;
 cam.layer.masksToBounds=overlay.layer.masksToBounds=NO;
 [practice orderOut:nil];practice=nil;practiceInfo=nil;leavePractice=nil;
 [self layoutTracking];[win makeKeyAndOrderFront:nil];
}
-(void)applicationDidChangeScreenParameters:(NSNotification*)note{
 if(practice)[self endEyePractice:nil];
}
-(void)keepGoalVisible{
 if(!practice)return;
 CGPoint p=goal.position;
 p.y=std::min(p.y,board.bounds.size.height-100.);
 if(NSPointInRect(p,NSInsetRect(cam.frame,-36,-36)))p.y=NSMaxY(cam.frame)+40;
 goal.position=p;
}
