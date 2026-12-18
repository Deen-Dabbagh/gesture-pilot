#pragma once
#include "Gesture.hpp"

// Vision and unflipped AppKit views both use a bottom-left origin.
inline GPPoint previewPoint(GPPoint p,double aspect,double width,double height,bool mirror){
 double w=std::min(width,height*aspect),h=w/aspect;
 return {(width-w)/2+w*(mirror?1-p.x:p.x),(height-h)/2+h*p.y};
}

#ifdef __OBJC__
@interface TrackingOverlay : NSView {
 OneEuro joints[21];
 double rendered;
}
@property double stamp;
@property(strong) VNHumanHandPoseObservation *hand;
@property(strong) VNFaceObservation *faceObservation;
@property double aspect;
@property BOOL mirrored;
@end

@implementation TrackingOverlay
-(void)drawRect:(NSRect)dirty{
 if(!_aspect)return;
 auto point=[&](double x,double y){
   auto p=previewPoint({x,y},_aspect,self.bounds.size.width,self.bounds.size.height,_mirrored);
   return NSMakePoint(p.x,p.y);
 };
 auto line=[](NSPoint a,NSPoint b,NSColor *color,double width){
   NSBezierPath *path=[NSBezierPath bezierPath];
   path.lineWidth=width;[path moveToPoint:a];[path lineToPoint:b];
   [color setStroke];[path stroke];
 };
 auto dot=[](NSPoint p,double radius,NSColor *color){
   [color setFill];
   [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(p.x-radius,p.y-radius,2*radius,2*radius)] fill];
 };
 if(_hand){
   #define J(n) [_hand recognizedPointForJointName:VNHumanHandPoseObservationJointName##n error:nullptr]
   VNRecognizedPoint *joint[]={J(Wrist),J(ThumbCMC),J(ThumbMP),J(ThumbIP),J(ThumbTip),
     J(IndexMCP),J(IndexPIP),J(IndexDIP),J(IndexTip),
     J(MiddleMCP),J(MiddlePIP),J(MiddleDIP),J(MiddleTip),
     J(RingMCP),J(RingPIP),J(RingDIP),J(RingTip),
     J(LittleMCP),J(LittlePIP),J(LittleDIP),J(LittleTip)};
   #undef J
   NSPoint pos[21];
   for(int k=0;k<21;k++){
     GPPoint raw{joint[k].x,joint[k].y};
     if(joint[k].confidence<=.35)joints[k]={};
     else if(rendered!=_stamp)joints[k].update(raw,_stamp);
     auto shown=joints[k].initialized?joints[k].value:raw;
     pos[k]=point(shown.x,shown.y);
     if(!k)continue;
     int parent=(k%4==1)?0:k-1;
     if(joint[k].confidence>.35&&joint[parent].confidence>.35)
       line(pos[parent],pos[k],NSColor.cyanColor,1.4);
   }
   rendered=_stamp;
   for(int k:{8,12}){
     NSColor *color=k==8?NSColor.systemOrangeColor:NSColor.systemPinkColor;
     if(joint[4].confidence>.4&&joint[k].confidence>.4)
       line(pos[4],pos[k],color,2.5);
   }
   for(int k=0;k<21;k++){
     if(joint[k].confidence<=0)continue;
     NSColor *color=joint[k].confidence<=.4?NSColor.redColor:
       k==8?NSColor.systemOrangeColor:k==12?NSColor.systemPinkColor:NSColor.whiteColor;
     dot(pos[k],k==8?5:k==4||k==12?4:2.5,color);
   }
 }
 VNFaceLandmarks2D *land=_faceObservation.landmarks;
 CGRect box=_faceObservation.boundingBox;
 auto eye=[&](VNFaceLandmarkRegion2D *outline,VNFaceLandmarkRegion2D *pupil){
   auto convert=[&](CGPoint p){return point(box.origin.x+p.x*box.size.width,box.origin.y+p.y*box.size.height);};
   for(NSUInteger j=0;j<outline.pointCount;j++){
     auto pts=outline.normalizedPoints;
     line(convert(pts[j]),convert(pts[(j+1)%outline.pointCount]),NSColor.yellowColor,1);
   }
   if(pupil.pointCount)dot(convert(pupil.normalizedPoints[0]),2,NSColor.yellowColor);
 };
 eye(land.leftEye,land.leftPupil);eye(land.rightEye,land.rightPupil);
}
@end
#endif
