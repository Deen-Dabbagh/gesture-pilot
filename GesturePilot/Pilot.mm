#import <Cocoa/Cocoa.h>
#import <Vision/Vision.h>
#import <AVFoundation/AVFoundation.h>
#import <ApplicationServices/ApplicationServices.h>
#import <QuartzCore/QuartzCore.h>
#include "Tracking.hpp"
#include "CalibrationStore.hpp"
#include "Overlay.hpp"
#include "HandCursor.hpp"
#include <atomic>
static bool eyeOffset(VNFaceLandmarkRegion2D *eye,VNFaceLandmarkRegion2D *pupil,GPPoint &p){
 if(eye.pointCount<4||!pupil.pointCount)return false;
 double lo=1,hi=0,top=0,bottom=1;
 for(int j=0;j<eye.pointCount;j++){
   CGPoint q=eye.normalizedPoints[j];lo=fmin(lo,q.x);hi=fmax(hi,q.x);
   bottom=fmin(bottom,q.y);top=fmax(top,q.y);
 }
 double w=hi-lo;if(w<.05||top-bottom<w*.09)return false;
 CGPoint q=pupil.normalizedPoints[0];
 p={(q.x-(lo+hi)/2)/w,(q.y-(top+bottom)/2)/w};
 return fabs(p.x)<.5&&fabs(p.y)<.35;
}

static NSTextField *label(NSView *v, NSString *s, int x,int y,int w,int size){
 NSTextField *f=[NSTextField labelWithString:s];
 f.font=[NSFont systemFontOfSize:size weight:NSFontWeightMedium];
 f.frame=NSMakeRect(x,y,w,size+9); [v addSubview:f]; return f;
}
static CALayer *circle(NSView *v,int radius,NSColor *color){
 CALayer *l=[CALayer layer]; l.bounds=CGRectMake(0,0,radius*2,radius*2);
 l.cornerRadius=radius;l.backgroundColor=color.CGColor;
 [v.layer addSublayer:l];return l;
}
@interface CalibrationWindow : NSWindow
@end
@implementation CalibrationWindow
-(BOOL)canBecomeKeyWindow{return YES;}
-(void)keyDown:(NSEvent*)event{
 if(event.keyCode==53){[NSApp sendAction:@selector(closeCalibration:) to:NSApp.delegate from:self];return;}
 [super keyDown:event];
}
@end

@interface Pilot : NSObject <NSWindowDelegate, NSApplicationDelegate, AVCaptureVideoDataOutputSampleBufferDelegate>{
 AVCaptureVideoPreviewLayer *preview;
 TrackingOverlay *overlay;
 NSTextField *diagnostics;
 NSURL *profileFile;
 NSString *cameraID,*calibrationSetup;
 NSButton *forget,*testGaze;
 BOOL previousAim,hasProfile;
 GazeModel model;HybridAim hybrid;double pursuitStart;
 NSButton *fine,*talk,*useEyes,*calibrate;
 NSTextField *voiceText,*eyeText,*hint;
 AVAudioRecorder *recorder;
 NSWindow *practice;NSButton *practiceButton,*leavePractice;NSTextField *practiceInfo;
 NSWindow *panel;CALayer *marker,*eyeDot;
 VNDetectFaceLandmarksRequest *face;
 std::atomic_bool scanEyes,calibrating;
 HeadMotion motion;Gaze gaze;GPPoint look;PoseGate poses;
 GazeFilter eyeFilter;int indexTarget;double lastEye;
 TargetCapture capture;
 BOOL showingResult,validating;Accuracy accuracy;
 CAShapeLayer *ring;
 NSTextField *detail;
 NSButton *primary,*secondary;
 NSWindow *win; NSView *cam,*board; NSTextField *status,*score;
 NSButton *mode,*pause; HandCursor *handCursor;CALayer *goal;
 AVCaptureSession *session; VNDetectHumanHandPoseRequest *request;
 IndexGuide guide;GPTracker tracker; BOOL live,paused,hit; int hits,travel;
 double lastFrame,armedAt; dispatch_queue_t worker;
}
@end
@implementation Pilot
#include "EyePractice.inc"
#include "PilotExtras.inc"
-(void)windowDidResize:(NSNotification*)note{[self layoutTracking];}
-(void)layoutTracking{
 NSSize size=win.contentView.bounds.size;
 CGFloat w=floor((size.width-68)/2),h=size.height-464;
 NSSize old=board.bounds.size;
 [CATransaction begin];[CATransaction setDisableActions:YES];
 cam.frame=NSMakeRect(24,340,w,h);
 board.frame=NSMakeRect(44+w,340,size.width-w-68,h);
 if(practice){
   size=practice.contentView.bounds.size;
   board.frame=practice.contentView.bounds;h=size.height;
   CGFloat width=floor(std::min(300.,std::min(size.width*.19,size.height*.32)));
   cam.frame=NSMakeRect(size.width-width-20,20,width,round(width*9/16));
   practiceInfo.frame=NSMakeRect(24,h-54,size.width-200,25);
   leavePractice.frame=NSMakeRect(size.width-164,h-60,144,34);
 }
 overlay.frame=cam.frame;preview.frame=cam.bounds;overlay.needsDisplay=YES;
 if(tracker.ready)[handCursor showAt:CGPointMake(tracker.cursor.x*board.bounds.size.width,(1-tracker.cursor.y)*h) size:board.bounds.size tracker:tracker];
 for(CALayer *item in @[goal,eyeDot]){
   CGPoint p=item.position;
   item.position=CGPointMake(p.x/old.width*board.bounds.size.width,p.y/old.height*h);
 }
 goal.position=CGPointMake(std::clamp(goal.position.x,32.,board.bounds.size.width-32.),
                           std::clamp(goal.position.y,32.,h-32.));
 [self keepGoalVisible];
 [CATransaction commit];
}
-(void)applicationDidFinishLaunching:(NSNotification*)note{
 win=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,820,686)
 styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable|NSWindowStyleMaskResizable backing:NSBackingStoreBuffered defer:NO];
 win.title=@"Gesture Pilot  /  0.2  /  Local preview";win.releasedWhenClosed=NO;
 win.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
 NSView *v=win.contentView;
 label(v,@"Gesture Pilot",24,624,330,28);
 score=label(v,@"Practice   •   0 hits",340,630,450,17);
 cam=[[NSView alloc]initWithFrame:NSMakeRect(24,340,296,222)];
 cam.wantsLayer=YES;cam.layer.backgroundColor=NSColor.blackColor.CGColor;[v addSubview:cam];
 session=[AVCaptureSession new];
 preview=[AVCaptureVideoPreviewLayer layerWithSession:session];
 preview.frame=cam.bounds;preview.videoGravity=AVLayerVideoGravityResizeAspect;[cam.layer addSublayer:preview];
 overlay=[[TrackingOverlay alloc]initWithFrame:cam.frame];overlay.wantsLayer=YES;[v addSubview:overlay];
 NSButton *lines=[NSButton checkboxWithTitle:@"Tracking lines" target:self action:@selector(toggleLines:)];
 lines.frame=NSMakeRect(24,570,145,30);lines.state=NSControlStateValueOn;[v addSubview:lines];
 diagnostics=label(v,@"Waiting for landmarks…",176,574,620,13);
 diagnostics.font=[NSFont monospacedSystemFontOfSize:13 weight:NSFontWeightMedium];
 board=[[NSView alloc]initWithFrame:NSMakeRect(340,340,456,222)];
 board.wantsLayer=YES;board.layer.backgroundColor=[NSColor colorWithSRGBRed:.05 green:.11 blue:.17 alpha:1].CGColor;
 [v addSubview:board];goal=circle(board,28,NSColor.systemTealColor);goal.position=CGPointMake(228,111);
 handCursor=[HandCursor layer];handCursor.hidden=YES;[board.layer addSublayer:handCursor];
 status=label(v,@"Waiting for camera permission…",24,300,775,16);
 label(v,@"Point with your index finger. Pinch the teal target and release. Hold a pinch to drag.",24,271,775,14);
 label(v,@"Raise index and middle fingers to scroll. Hold Esc to return to practice and pause.",24,248,775,14);
 eyeDot=circle(board,7,NSColor.systemYellowColor);eyeDot.hidden=YES;
 label(v,@"Hold an open palm to pause. Pinch thumb and middle finger for a right-click.",24,225,775,14);
 calibrate=[NSButton buttonWithTitle:@"Calibrate gaze" target:self action:@selector(calibrate:)];
 calibrate.frame=NSMakeRect(20,177,153,34);[v addSubview:calibrate];
 useEyes=[NSButton checkboxWithTitle:@"Aim with eyes" target:self action:@selector(changeAim:)];
 useEyes.enabled=NO;useEyes.frame=NSMakeRect(185,177,146,34);[v addSubview:useEyes];
 fine=[NSButton checkboxWithTitle:@"Fine-tune with hand" target:self action:@selector(changeAim:)];
 fine.enabled=NO;fine.frame=NSMakeRect(340,177,180,34);[v addSubview:fine];
 eyeText=label(v,@"9 dots + two moving passes",525,184,275,13);
 talk=[NSButton buttonWithTitle:@"Speak  •  3 sec" target:self action:@selector(listen:)];
 talk.frame=NSMakeRect(20,132,153,34);[v addSubview:talk];
 voiceText=label(v,@"Local Whisper  •  Press Speak, then give one command.",185,139,610,14);
 label(v,@"Pause, resume, practice mode, click, right click, scroll up/down, open Safari or open Finder",24,102,776,14);
 pause=[NSButton buttonWithTitle:@"Pause" target:self action:@selector(togglePause:)];
 mode=[NSButton buttonWithTitle:@"Enable Mac control" target:self action:@selector(toggleMode:)];
 pause.frame=NSMakeRect(20,30,130,36);mode.frame=NSMakeRect(160,30,210,36);
 mode.enabled=NO;[v addSubview:pause];[v addSubview:mode];
 label(v,@"3 hits unlock Mac control",386,36,210,14);
 practiceButton=[NSButton buttonWithTitle:@"Full-screen eye practice" target:self action:@selector(startEyePractice:)];
 practiceButton.frame=NSMakeRect(585,30,215,36);practiceButton.enabled=NO;[v addSubview:practiceButton];
 testGaze=[NSButton buttonWithTitle:@"Test gaze accuracy" target:self action:@selector(calibrate:)];
 testGaze.frame=NSMakeRect(380,68,200,30);testGaze.enabled=NO;[v addSubview:testGaze];
 forget=[NSButton buttonWithTitle:@"Forget saved gaze" target:self action:@selector(forgetCalibration:)];
 forget.frame=NSMakeRect(585,68,215,30);forget.enabled=NO;[v addSubview:forget];
 for(NSView *view in v.subviews)
   if(view.frame.origin.y>=570)view.autoresizingMask=NSViewMinYMargin;
 win.contentMinSize=NSMakeSize(820,686);
 win.delegate=self;win.collectionBehavior=NSWindowCollectionBehaviorFullScreenPrimary;
 NSRect available=[win contentRectForFrameRect:NSScreen.mainScreen.visibleFrame];
 [win setContentSize:NSMakeSize(floor(available.size.width*.96),floor(available.size.height*.97))];
 [self layoutTracking];
 [win center];[win makeKeyAndOrderFront:nil];[NSApp activateIgnoringOtherApps:YES];
 worker=dispatch_queue_create("pilot.camera",DISPATCH_QUEUE_SERIAL);
 [NSTimer scheduledTimerWithTimeInterval:.04 repeats:YES block:^(NSTimer *timer){
   self->forget.enabled=self->profileFile&&!self->live&&!self->panel&&!self->practice&&self->hasProfile;
   self->practiceButton.enabled=self->gaze.ready&&!self->live&&!self->paused&&!self->panel&&!self->practice;
   self->testGaze.enabled=self->practiceButton.enabled;
   if(self->practice)[self updatePractice];
   if(self->panel){
     [self calibrationTick];
     return;
   }
   if(!self->paused && (CGEventSourceKeyState(kCGEventSourceStateCombinedSessionState,53) ||
      (self->live && CACurrentMediaTime()-self->armedAt>60))) [self togglePause:nil];
   if(self->lastFrame && CACurrentMediaTime()-self->lastFrame>.45 && !self->paused){
     [self clearLines];[self clearTracking];self->lastFrame=0;self->poses={};self->lastEye=0;self->eyeDot.hidden=YES;
     self->status.stringValue=@"Camera stalled. Check camera access and lighting.";
   }
 }];
 [AVCaptureDevice requestAccessForMediaType:AVMediaTypeVideo completionHandler:^(BOOL ok){
   dispatch_async(dispatch_get_main_queue(),^{
    if(ok)[self startCamera];else self->status.stringValue=@"Allow Camera in Privacy & Security, then reopen Gesture Pilot.";
   });
 }];
}
-(void)clearLines{
 overlay.hand=nil;overlay.faceObservation=nil;overlay.needsDisplay=YES;
 diagnostics.stringValue=@"";
}
-(void)toggleLines:(NSButton*)sender{
 overlay.hidden=!sender.state;[self clearLines];
}
-(void)changeAim:(id)sender{
 [self clearTracking];eyeFilter={};lastEye=0;eyeDot.hidden=YES;scanEyes.store(useEyes.state!=0);
 fine.enabled=useEyes.state!=0;
 eyeText.stringValue=fine.enabled&&fine.state?@"Look, raise hand, then adjust":useEyes.state?@"Yellow dot follows your eyes":@"Hand aiming  •  Gaze off";
}
-(void)startCamera{
 NSError *error=nil;
 AVCaptureDevice *d=[AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeVideo];
 AVCaptureDeviceInput *in=d?[AVCaptureDeviceInput deviceInputWithDevice:d error:&error]:nil;
 AVCaptureVideoDataOutput *out=[AVCaptureVideoDataOutput new];
 out.alwaysDiscardsLateVideoFrames=YES;
 if(!in||![session canAddInput:in]){status.stringValue=error.localizedDescription?:@"No camera found.";return;}
 [session addInput:in];
 if([session canSetSessionPreset:AVCaptureSessionPreset1280x720])session.sessionPreset=AVCaptureSessionPreset1280x720;
 if(![session canAddOutput:out]){status.stringValue=@"Camera output unavailable.";return;}
 [session addOutput:out];
 AVCaptureConnection *c=[out connectionWithMediaType:AVMediaTypeVideo];
 if(c.isVideoMirroringSupported){c.automaticallyAdjustsVideoMirroring=NO;c.videoMirrored=NO;}
 if(preview.connection.isVideoMirroringSupported){
   preview.connection.automaticallyAdjustsVideoMirroring=NO;
   preview.connection.videoMirrored=YES;
 }
 face=[VNDetectFaceLandmarksRequest new];request=[VNDetectHumanHandPoseRequest new];request.maximumHandCount=1;
 cameraID=d.uniqueID;
 NSURL *support=[NSFileManager.defaultManager URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask].firstObject;
 profileFile=[support URLByAppendingPathComponent:@"Gesture Pilot/eye-calibration.plist"];
 hasProfile=profileFile&&[NSFileManager.defaultManager fileExistsAtPath:profileFile.path];
 if(hasProfile){
   if([self restoreCalibration]){
     useEyes.enabled=YES;
     eyeText.stringValue=@"Saved gaze ready • Aim or practice";
   }else eyeText.stringValue=@"Saved gaze unavailable • Recalibrate";
 }
 [out setSampleBufferDelegate:self queue:worker];
 status.stringValue=@"Starting camera…";
 dispatch_async(worker,^{[self->session startRunning];});
}
-(void)captureOutput:(AVCaptureOutput*)output didOutputSampleBuffer:(CMSampleBufferRef)sample fromConnection:(AVCaptureConnection*)connection{
 @autoreleasepool{
 double stamp=CACurrentMediaTime();
 VNImageRequestHandler *handler=[[VNImageRequestHandler alloc]initWithCMSampleBuffer:sample options:@{}];
 NSError *err=nil;
 bool faceOnly=calibrating.load();
 bool eyes=scanEyes.load();
 if(faceOnly&&!eyes)return;
 NSArray *requests=faceOnly?@[face]:eyes?@[request,face]:@[request];
 BOOL ok=[handler performRequests:requests error:&err];
 GPPoint left,right;
 VNFaceObservation *obs=eyes&&ok?face.results.firstObject:nil;
 VNFaceLandmarks2D *land=obs.landmarks;
 GPPoint angles{obs.yaw.doubleValue,obs.pitch.doubleValue};
 bool hasPose=obs.yaw&&obs.pitch&&std::isfinite(angles.x)&&std::isfinite(angles.y);
 bool eyesValid=eyeOffset(land.leftEye,land.leftPupil,left)&&eyeOffset(land.rightEye,land.rightPupil,right);
 GPPoint eyesPoint{(left.x+right.x)/2,(left.y+right.y)/2};
 if(faceOnly){
   dispatch_async(dispatch_get_main_queue(),^{
     if(self->panel&&CACurrentMediaTime()-stamp<=.4)
       [self eyeSample:eyesPoint angles:angles hasPose:hasPose valid:eyesValid time:stamp];
   });
   return;
 }
 VNHumanHandPoseObservation *h=ok?request.results.firstObject:nil;
 #define JOINT(n) [h recognizedPointForJointName:VNHumanHandPoseObservationJointName##n error:nullptr]
 VNRecognizedPoint *i=JOINT(IndexTip),*t=JOINT(ThumbTip),*a=JOINT(IndexMCP),*b=JOINT(LittleMCP);
 VNRecognizedPoint *m=JOINT(MiddleTip),*r=JOINT(RingTip),*mp=JOINT(MiddlePIP),*rp=JOINT(RingPIP),*ip=JOINT(IndexPIP);
 VNRecognizedPoint *dip=JOINT(IndexDIP),*l=JOINT(LittleTip),*lp=JOINT(LittlePIP);
 #undef JOINT
 CVPixelBufferRef buf=CMSampleBufferGetImageBuffer(sample);
 double aspect=double(CVPixelBufferGetWidth(buf))/CVPixelBufferGetHeight(buf);
 auto dist=[aspect](VNRecognizedPoint *p,VNRecognizedPoint *q){return hypot((p.x-q.x)*aspect,p.y-q.y);};
 double width=dist(a,b);
 BOOL valid=i.confidence>.4&&t.confidence>.4&&a.confidence>.35&&b.confidence>.35&&width>.045;
 BOOL two=m.confidence>.4&&r.confidence>.35&&mp.confidence>.35&&rp.confidence>.35&&ip.confidence>.35&&m.y>mp.y+.025&&i.y>ip.y+.025&&r.y<rp.y;
 GPPoint palmCenter{1-(a.x+b.x)/2,1-(a.y+b.y)/2};
 GPPoint rawTip{1-i.x,1-i.y},knuckle{1-dip.x,1-dip.y};
 bool indexOK=i.confidence>.4,knuckleOK=dip.confidence>.4;
 double gap=valid?dist(i,t)/width:0;
 double middleGap=valid&&m.confidence>.4?dist(m,t)/width:-1;
 bool palm=valid&&gap>.75&&m.confidence>.4&&r.confidence>.4&&l.confidence>.4&&ip.confidence>.35&&mp.confidence>.35&&rp.confidence>.35&&lp.confidence>.35&&i.y>ip.y+.03&&m.y>mp.y+.03&&r.y>rp.y+.025&&l.y>lp.y+.015&&dist(i,l)>width*1.15;
 bool middle=valid&&m.confidence>.5&&gap>.55&&dist(m,t)<width*.28&&ip.confidence>.4&&i.y>ip.y+.025;
 dispatch_async(dispatch_get_main_queue(),^{
    if(self->paused||stamp<self->armedAt||CACurrentMediaTime()-stamp>.4)return;
    self->lastFrame=stamp;
    if(self->panel){[self eyeSample:eyesPoint angles:angles hasPose:hasPose valid:eyesValid time:stamp];return;}
    [self eyeSample:eyesPoint angles:angles hasPose:hasPose valid:eyesValid time:stamp];
    if(!self->overlay.hidden){
      self->overlay.stamp=stamp;self->overlay.hand=h;self->overlay.faceObservation=obs;self->overlay.aspect=aspect;
      self->overlay.mirrored=self->preview.connection.videoMirrored;
      self->overlay.needsDisplay=YES;
      NSString *state=!h?@"No hand":!valid?@"Weak hand":self->tracker.held?@"Held":
        palm?@"Palm":middle?@"Right pinch":two&&gap>.55?@"Scroll pose":gap<.32?@"Pinch pose":@"Point";
      self->diagnostics.stringValue=[NSString stringWithFormat:@"%@%@  |  Index %@  Middle %@  |  Eyes %@",state,
        gap<.32&&middleGap>=0&&middleGap<.28?@" (both near)":@"",
        valid?[NSString stringWithFormat:@"%.2f",gap]:@"—",
        middleGap>=0?[NSString stringWithFormat:@"%.2f",middleGap]:@"—",
        !eyes?@"off":eyesValid?@"tracked":@"lost"];
    }
    Pose pose=palm?Pose::palm:middle?Pose::middlePinch:Pose::none;
    bool fired=self->poses.update(pose,stamp);
    if(palm&&fired){[self togglePause:nil];return;}
    bool gazeMode=self->useEyes.state!=0;
    if(gazeMode&&!self->lastEye){[self clearTracking];self->status.stringValue=@"Eyes lost. Face the camera or turn off eye aiming.";return;}
    GPPoint tip=indexOK?self->guide.update(rawTip,knuckle,knuckleOK,stamp):rawTip;
    if(!valid){
      if(self->tracker.freezeLoss(stamp)){
        if(!self->tracker.held)self->tracker.closed=0;
        self->status.stringValue=@"Pinch obscured • Holding position";
        return;
      }
      if(!gazeMode&&self->tracker.coast(stamp)){
        if(indexOK)[self handle:GPEvent{GPMove,self->tracker.move(tip,stamp)}];
        self->status.stringValue=indexOK?@"Following index finger. Show thumb to click.":@"Waiting for index finger…";
        return;
      }
      [self clearTracking];
      if(gazeMode&&self->fine.state){
        self->status.stringValue=@"Look at a target, then raise your hand to fine-tune.";
      }else if(gazeMode){
        [self handle:GPEvent{GPMove,self->look}];
        self->status.stringValue=@"Gaze aiming   •   Show a hand to pinch or use voice";
      }else self->status.stringValue=err.localizedDescription?:@"Show one hand with thumb and index finger apart.";
      return;
    }
    if(gazeMode&&!self->fine.state&&!self->tracker.ready){
      // The open-hand gate arms clicks, not gaze movement.
      if(pose==Pose::none)self->tracker.feed(tip,gap,two,stamp,&self->look);
      [self handle:GPEvent{GPMove,self->look}];
      return;
    }
    if(pose!=Pose::none&&!self->tracker.held){
      self->tracker.closed=0;
      if(middle&&fired&&self->tracker.ready){
        [self clickAt:gazeMode&&!self->fine.state?self->look:self->tracker.cursor right:YES];
        self->voiceText.stringValue=self->live?@"Right click":@"Practice  •  Right click";
      }
      self->status.stringValue=palm?@"Hold palm to pause":@"Middle pinch  •  Release to continue";
      return;
    }
    bool mixed=gazeMode&&self->fine.state;
    GPPoint aim=mixed?self->hybrid.update(tip,self->look,stamp):self->look;
    GPEvent e=self->tracker.feed(tip,gap,two,stamp,gazeMode?&aim:nullptr,(!gazeMode||mixed)?&palmCenter:nullptr);
    if(mixed&&self->tracker.ready&&!self->hybrid.locked)
      self->hybrid.lock(tip,self->look,stamp);
    [self handle:e];
 });
 }
}
-(void)handle:(GPEvent)e{
 CGPoint p=CGPointMake(e.p.x*board.bounds.size.width,(1-e.p.y)*board.bounds.size.height);
 [CATransaction begin];[CATransaction setDisableActions:YES];
 handCursor.hidden=!tracker.ready;
 if(tracker.ready)[handCursor showAt:p size:board.bounds.size tracker:tracker];
 [CATransaction commit];
 if(e.action==GPDown)hit=hypot(p.x-goal.position.x,p.y-goal.position.y)<28;
 if(e.action==GPUp&&hit&&!live){
   hits++;hit=NO;mode.enabled=hits>=3;
   goal.position=CGPointMake((60+(hits*213)%336)*board.bounds.size.width/456.,(42+(hits*83)%138)*board.bounds.size.height/222.);
 }
 if(e.action==GPUp)[self keepGoalVisible];
 if(e.action==GPScroll)travel+=e.dy;
 score.stringValue=live?@"MAC CONTROL   •   Hold Esc to stop":[NSString stringWithFormat:@"Practice   •   %d hits    /    Scroll %d",hits,travel];
 status.stringValue=!tracker.ready?@"Open thumb and index finger to start.":tracker.dragging?@"Dragging   •   Release to drop":tracker.held?@"Pinch held   •   Release to drop":tracker.scrolling?@"Scrolling":@"Tracking   •   Pinch to click";
 if(useEyes.state&&fine.state&&tracker.ready&&!tracker.held&&!tracker.scrolling)
   status.stringValue=@"Move your finger to adjust. Pinch to click. Lower your hand to aim again.";
 if(!live||e.action==GPIdle)return;
 CGRect rect=CGDisplayBounds(CGMainDisplayID());
 CGPoint screen=CGPointMake(rect.origin.x+e.p.x*(rect.size.width-1),rect.origin.y+e.p.y*(rect.size.height-1));
 CGEventType type=e.action==GPDown?kCGEventLeftMouseDown:e.action==GPUp?kCGEventLeftMouseUp:e.action==GPDrag?kCGEventLeftMouseDragged:kCGEventMouseMoved;
 CGEventRef event=e.action==GPScroll?CGEventCreateScrollWheelEvent(NULL,kCGScrollEventUnitPixel,1,e.dy):CGEventCreateMouseEvent(NULL,type,screen,kCGMouseButtonLeft);
 if(event){CGEventPost(kCGHIDEventTap,event);CFRelease(event);}
}
-(void)clearTracking{
 guide={};hybrid={};hit=NO;GPEvent e=tracker.reset();if(e.action==GPUp)[self handle:e];handCursor.hidden=YES;
}
-(void)togglePause:(id)sender{
 [self endEyePractice:nil];
 [self clearLines];[self clearTracking];eyeDot.hidden=YES;eyeFilter={};lastEye=0;poses={};live=NO;paused=!paused;armedAt=CACurrentMediaTime();
 calibrate.enabled=!paused;useEyes.enabled=!paused&&gaze.ready;fine.enabled=useEyes.enabled&&useEyes.state;
 pause.title=paused?@"Resume":@"Pause";mode.title=@"Enable Mac control";mode.enabled=!paused&&hits>=3;
 status.stringValue=paused?@"Paused   •   Camera preview remains on. Close the window to quit.":@"Practice resumed";
 score.stringValue=@"Practice";
}
-(void)toggleMode:(id)sender{
 if(practice)return;
 if(!live&&!AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)@{(__bridge NSString*)kAXTrustedCheckOptionPrompt:@YES})){
   status.stringValue=@"Allow Accessibility for Gesture Pilot, then try again. Restart if needed.";return;
 }
 [self clearTracking];poses={};live=!live;armedAt=CACurrentMediaTime();
 calibrate.enabled=!live;useEyes.enabled=!live&&gaze.ready;fine.enabled=useEyes.enabled&&useEyes.state;
 mode.title=live?@"Back to practice":@"Enable Mac control";
 score.stringValue=live?@"MAC CONTROL   •   60 seconds":@"Practice";
}
-(BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)app{return YES;}
-(void)applicationWillTerminate:(NSNotification*)note{[recorder stop];[recorder deleteRecording];[self clearTracking];}
@end
int main(){
 @autoreleasepool{
 NSApplication *app=[NSApplication sharedApplication];[app setActivationPolicy:NSApplicationActivationPolicyRegular];
 __attribute__((objc_precise_lifetime)) Pilot *pilot=[Pilot new];app.delegate=pilot;[app run];
 }
 return 0;
}
