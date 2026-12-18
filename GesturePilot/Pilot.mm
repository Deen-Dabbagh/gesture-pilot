#import <Cocoa/Cocoa.h>
#import <Vision/Vision.h>
#import <AVFoundation/AVFoundation.h>
#import <ApplicationServices/ApplicationServices.h>
#import <QuartzCore/QuartzCore.h>
#include "Controls.hpp"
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

@interface Pilot : NSObject <NSApplicationDelegate, AVCaptureVideoDataOutputSampleBufferDelegate>{
 NSButton *talk,*useEyes,*calibrate;
 NSTextField *voiceText,*eyeText,*hint;
 AVAudioRecorder *recorder;
 NSWindow *panel;CALayer *marker,*eyeDot;
 VNDetectFaceLandmarksRequest *face;
 std::atomic_bool scanEyes;
 Gaze gaze;GPPoint look;PoseGate poses;
 int indexTarget;double lastEye;
 TargetCapture capture;
 BOOL showingResult,validating;Accuracy accuracy;
 CAShapeLayer *ring;
 NSTextField *detail;
 NSButton *primary,*secondary;
 NSWindow *win; NSView *board; NSTextField *status,*score;
 NSButton *mode,*pause; CALayer *dot,*goal;
 AVCaptureSession *session; VNDetectHumanHandPoseRequest *request;
 GPTracker tracker; BOOL live,paused,hit; int hits,travel;
 double lastFrame,armedAt; dispatch_queue_t worker;
}
@end
@implementation Pilot
#include "PilotExtras.inc"
-(void)applicationDidFinishLaunching:(NSNotification*)note{
 win=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,820,650)
 styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable backing:NSBackingStoreBuffered defer:NO];
 win.title=@"Gesture Pilot  /  0.2  /  Local preview";win.releasedWhenClosed=NO;
 win.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
 NSView *v=win.contentView;
 label(v,@"Gesture Pilot",24,588,330,28);
 score=label(v,@"Practice   •   0 hits",340,594,450,17);
 NSView *cam=[[NSView alloc]initWithFrame:NSMakeRect(24,340,296,222)];
 cam.wantsLayer=YES;cam.layer.backgroundColor=NSColor.blackColor.CGColor;[v addSubview:cam];
 session=[AVCaptureSession new];
 AVCaptureVideoPreviewLayer *preview=[AVCaptureVideoPreviewLayer layerWithSession:session];
 preview.frame=cam.bounds;preview.videoGravity=AVLayerVideoGravityResizeAspectFill;[cam.layer addSublayer:preview];
 board=[[NSView alloc]initWithFrame:NSMakeRect(340,340,456,222)];
 board.wantsLayer=YES;board.layer.backgroundColor=[NSColor colorWithSRGBRed:.05 green:.11 blue:.17 alpha:1].CGColor;
 [v addSubview:board];goal=circle(board,28,NSColor.systemTealColor);goal.position=CGPointMake(228,111);
 dot=circle(board,9,NSColor.whiteColor);dot.hidden=YES;
 status=label(v,@"Waiting for camera permission…",24,300,775,16);
 label(v,@"Point with your index finger. Pinch the teal target and release. Hold a pinch to drag.",24,271,775,14);
 label(v,@"Raise index and middle fingers to scroll. Hold Esc to return to practice and pause.",24,248,775,14);
 eyeDot=circle(board,7,NSColor.systemYellowColor);eyeDot.hidden=YES;
 label(v,@"Hold an open palm to pause. Pinch thumb and middle finger for a right-click.",24,225,775,14);
 calibrate=[NSButton buttonWithTitle:@"Calibrate gaze" target:self action:@selector(calibrate:)];
 calibrate.frame=NSMakeRect(20,177,153,34);[v addSubview:calibrate];
 useEyes=[NSButton checkboxWithTitle:@"Aim with eyes" target:self action:@selector(changeAim:)];
 useEyes.enabled=NO;useEyes.frame=NSMakeRect(185,177,146,34);[v addSubview:useEyes];
 eyeText=label(v,@"Experimental  •  Look at 9 dots to calibrate.",340,184,460,14);
 talk=[NSButton buttonWithTitle:@"Speak  •  3 sec" target:self action:@selector(listen:)];
 talk.frame=NSMakeRect(20,132,153,34);[v addSubview:talk];
 voiceText=label(v,@"Local Whisper  •  Press Speak, then give one command.",185,139,610,14);
 label(v,@"Pause, resume, practice mode, click, right click, scroll up/down, open Safari or open Finder",24,102,776,14);
 pause=[NSButton buttonWithTitle:@"Pause" target:self action:@selector(togglePause:)];
 mode=[NSButton buttonWithTitle:@"Enable Mac control" target:self action:@selector(toggleMode:)];
 pause.frame=NSMakeRect(20,30,130,36);mode.frame=NSMakeRect(160,30,210,36);
 mode.enabled=NO;[v addSubview:pause];[v addSubview:mode];
 label(v,@"Hit 3 targets to unlock Mac control.",390,36,410,14);
 [win center];[win makeKeyAndOrderFront:nil];[NSApp activateIgnoringOtherApps:YES];
 worker=dispatch_queue_create("pilot.camera",DISPATCH_QUEUE_SERIAL);
 [NSTimer scheduledTimerWithTimeInterval:.04 repeats:YES block:^(NSTimer *timer){
   if(self->panel){
     [self calibrationTick];
     return;
   }
   if(!self->paused && (CGEventSourceKeyState(kCGEventSourceStateCombinedSessionState,53) ||
      (self->live && CACurrentMediaTime()-self->armedAt>60))) [self togglePause:nil];
   if(self->lastFrame && CACurrentMediaTime()-self->lastFrame>.45 && !self->paused){
     [self clearTracking];self->lastFrame=0;self->poses={};self->lastEye=0;self->eyeDot.hidden=YES;
     self->status.stringValue=@"Camera stalled. Check camera access and lighting.";
   }
 }];
 [AVCaptureDevice requestAccessForMediaType:AVMediaTypeVideo completionHandler:^(BOOL ok){
   dispatch_async(dispatch_get_main_queue(),^{
    if(ok)[self startCamera];else self->status.stringValue=@"Allow Camera in Privacy & Security, then reopen Gesture Pilot.";
   });
 }];
}
-(void)changeAim:(id)sender{
 [self clearTracking];lastEye=0;eyeDot.hidden=YES;scanEyes.store(useEyes.state!=0);
 eyeText.stringValue=useEyes.state?@"Yellow dot follows your eyes":@"Hand aiming  •  Gaze off";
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
 face=[VNDetectFaceLandmarksRequest new];request=[VNDetectHumanHandPoseRequest new];request.maximumHandCount=1;
 [out setSampleBufferDelegate:self queue:worker];
 status.stringValue=@"Starting camera…";
 dispatch_async(worker,^{[self->session startRunning];});
}
-(void)captureOutput:(AVCaptureOutput*)output didOutputSampleBuffer:(CMSampleBufferRef)sample fromConnection:(AVCaptureConnection*)connection{
 @autoreleasepool{
 double stamp=CACurrentMediaTime();
 VNImageRequestHandler *handler=[[VNImageRequestHandler alloc]initWithCMSampleBuffer:sample options:@{}];
 NSError *err=nil;
 bool eyes=scanEyes.load();
 BOOL ok=[handler performRequests:eyes?@[request,face]:@[request] error:&err];
 GPPoint left,right;
 VNFaceLandmarks2D *land=eyes&&ok?face.results.firstObject.landmarks:nil;
 bool eyesValid=eyeOffset(land.leftEye,land.leftPupil,left)&&eyeOffset(land.rightEye,land.rightPupil,right);
 GPPoint eyesPoint{(left.x+right.x)/2,(left.y+right.y)/2};
 VNHumanHandPoseObservation *h=ok?request.results.firstObject:nil;
 #define JOINT(n) [h recognizedPointForJointName:VNHumanHandPoseObservationJointName##n error:nullptr]
 VNRecognizedPoint *i=JOINT(IndexTip),*t=JOINT(ThumbTip),*a=JOINT(IndexMCP),*b=JOINT(LittleMCP);
 VNRecognizedPoint *m=JOINT(MiddleTip),*r=JOINT(RingTip),*mp=JOINT(MiddlePIP),*rp=JOINT(RingPIP),*ip=JOINT(IndexPIP);
 VNRecognizedPoint *l=JOINT(LittleTip),*lp=JOINT(LittlePIP);
 #undef JOINT
 CVPixelBufferRef buf=CMSampleBufferGetImageBuffer(sample);
 double aspect=double(CVPixelBufferGetWidth(buf))/CVPixelBufferGetHeight(buf);
 auto dist=[aspect](VNRecognizedPoint *p,VNRecognizedPoint *q){return hypot((p.x-q.x)*aspect,p.y-q.y);};
 double width=dist(a,b);
 BOOL valid=i.confidence>.4&&t.confidence>.4&&a.confidence>.35&&b.confidence>.35&&width>.045;
 BOOL two=m.confidence>.4&&r.confidence>.35&&mp.confidence>.35&&rp.confidence>.35&&ip.confidence>.35&&m.y>mp.y+.025&&i.y>ip.y+.025&&r.y<rp.y;
 GPPoint tip{1-i.x,1-i.y};double gap=valid?dist(i,t)/width:0;
 bool palm=valid&&gap>.75&&m.confidence>.4&&r.confidence>.4&&l.confidence>.4&&ip.confidence>.35&&mp.confidence>.35&&rp.confidence>.35&&lp.confidence>.35&&i.y>ip.y+.03&&m.y>mp.y+.03&&r.y>rp.y+.025&&l.y>lp.y+.015&&dist(i,l)>width*1.15;
 bool middle=valid&&m.confidence>.5&&gap>.55&&dist(m,t)<width*.28&&ip.confidence>.4&&i.y>ip.y+.025;
 dispatch_async(dispatch_get_main_queue(),^{
    if(self->paused||stamp<self->armedAt||CACurrentMediaTime()-stamp>.4)return;
    self->lastFrame=stamp;
    if(self->panel){[self eyeSample:eyesPoint valid:eyesValid time:stamp];return;}
    [self eyeSample:eyesPoint valid:eyesValid time:stamp];
    Pose pose=palm?Pose::palm:middle?Pose::middlePinch:Pose::none;
    bool fired=self->poses.update(pose,stamp);
    if(palm&&fired){[self togglePause:nil];return;}
    bool gazeMode=self->useEyes.state!=0;
    if(gazeMode&&!self->lastEye){[self clearTracking];self->status.stringValue=@"Eyes lost. Face the camera or turn off eye aiming.";return;}
    if(!valid){
      [self clearTracking];
      if(gazeMode){
        [self handle:GPEvent{GPMove,self->look}];
        self->status.stringValue=@"Gaze aiming   •   Show a hand to pinch or use voice";
      }else self->status.stringValue=err.localizedDescription?:@"Show one hand with thumb and index finger apart.";
      return;
    }
    if(pose!=Pose::none&&!self->tracker.held){
      if(middle&&fired&&self->tracker.ready){
        [self clickAt:gazeMode?self->look:self->tracker.cursor right:YES];
        self->voiceText.stringValue=self->live?@"Right click":@"Practice  •  Right click";
      }
      self->status.stringValue=palm?@"Hold palm to pause":@"Middle pinch  •  Release to continue";
      return;
    }
    GPEvent e=self->tracker.feed(tip,gap,two);
    if(gazeMode){
      if(e.action!=GPDown&&e.action!=GPUp)self->tracker.cursor=self->look;
      e.p=self->tracker.cursor;
    }
    [self handle:e];
 });
 }
}
-(void)handle:(GPEvent)e{
 CGPoint p=CGPointMake(e.p.x*456,(1-e.p.y)*222);
 [CATransaction begin];[CATransaction setDisableActions:YES];
 dot.hidden=!tracker.ready;dot.position=p;
 dot.backgroundColor=(tracker.held?NSColor.systemOrangeColor:NSColor.whiteColor).CGColor;
 [CATransaction commit];
 if(e.action==GPDown)hit=hypot(p.x-goal.position.x,p.y-goal.position.y)<28;
 if(e.action==GPUp&&hit&&!live){
   hits++;hit=NO;mode.enabled=hits>=3;
   goal.position=CGPointMake(60+(hits*213)%336,42+(hits*83)%138);
 }
 if(e.action==GPScroll)travel+=e.dy;
 score.stringValue=live?@"MAC CONTROL   •   Hold Esc to stop":[NSString stringWithFormat:@"Practice   •   %d hits    /    Scroll %d",hits,travel];
 status.stringValue=!tracker.ready?@"Open thumb and index finger to start.":tracker.held?@"Pinch held   •   Release to drop":tracker.scrolling?@"Scrolling":@"Tracking   •   Pinch to click";
 if(!live||e.action==GPIdle)return;
 CGRect rect=CGDisplayBounds(CGMainDisplayID());
 CGPoint screen=CGPointMake(rect.origin.x+e.p.x*(rect.size.width-1),rect.origin.y+e.p.y*(rect.size.height-1));
 CGEventType type=e.action==GPDown?kCGEventLeftMouseDown:e.action==GPUp?kCGEventLeftMouseUp:e.action==GPDrag?kCGEventLeftMouseDragged:kCGEventMouseMoved;
 CGEventRef event=e.action==GPScroll?CGEventCreateScrollWheelEvent(NULL,kCGScrollEventUnitPixel,1,e.dy):CGEventCreateMouseEvent(NULL,type,screen,kCGMouseButtonLeft);
 if(event){CGEventPost(kCGHIDEventTap,event);CFRelease(event);}
}
-(void)clearTracking{
 hit=NO;GPEvent e=tracker.reset();if(e.action==GPUp)[self handle:e];dot.hidden=YES;
}
-(void)togglePause:(id)sender{
 [self clearTracking];eyeDot.hidden=YES;lastEye=0;poses={};live=NO;paused=!paused;armedAt=CACurrentMediaTime();
 calibrate.enabled=!paused;useEyes.enabled=!paused&&gaze.ready;
 pause.title=paused?@"Resume":@"Pause";mode.title=@"Enable Mac control";mode.enabled=!paused&&hits>=3;
 status.stringValue=paused?@"Paused   •   Camera preview remains on. Close the window to quit.":@"Practice resumed";
 score.stringValue=@"Practice";
}
-(void)toggleMode:(id)sender{
 if(!live&&!AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)@{(__bridge NSString*)kAXTrustedCheckOptionPrompt:@YES})){
   status.stringValue=@"Allow Accessibility for Gesture Pilot, then try again. Restart if needed.";return;
 }
 [self clearTracking];poses={};live=!live;armedAt=CACurrentMediaTime();
 calibrate.enabled=!live;useEyes.enabled=!live&&gaze.ready;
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
