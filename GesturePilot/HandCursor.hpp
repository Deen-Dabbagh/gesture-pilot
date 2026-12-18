#pragma once
// The index pad is the hit point. Keep the illustration inside the board
// and connect it to the true location when pointing along an edge.
@interface HandCursor : CALayer {
 CAShapeLayer *outline,*skin,*crease,*contact,*leader;
 double closure,extension;
 double lastDraw;
}
-(void)showAt:(CGPoint)p size:(CGSize)size tracker:(const GPTracker&)state;
@end

@implementation HandCursor
-(instancetype)init{
 if((self=[super init])){
   auto stroke=[&](CGFloat width,NSColor *color){
     CAShapeLayer *s=[CAShapeLayer layer];
     s.lineWidth=width;s.strokeColor=color.CGColor;s.fillColor=nil;
     s.lineCap=kCALineCapRound;s.lineJoin=kCALineJoinRound;
     [self addSublayer:s];return s;
   };
   leader=stroke(1.5,NSColor.whiteColor);
   outline=stroke(13,NSColor.blackColor);
   skin=stroke(9,NSColor.whiteColor);
   crease=stroke(1.6,NSColor.darkGrayColor);
   contact=stroke(2,NSColor.whiteColor);
   self.shadowColor=NSColor.blackColor.CGColor;self.shadowOpacity=.45;
   self.shadowRadius=3;self.shadowOffset=CGSizeMake(0,-2);
 }
 return self;
}
-(void)showAt:(CGPoint)p size:(CGSize)size tracker:(const GPTracker&)state{
 double now=CACurrentMediaTime();
 double k=1-exp(-(now-lastDraw)/.045);lastDraw=now;
 closure+=k*((state.held?1.:std::clamp((.8-state.gapShown)/.55,0.,1.))-closure);
 extension+=k*((state.scrolling?1.:0.)-extension);
 self.position=p;
 double x=std::clamp(p.x,32.,size.width-40.)-p.x;
 double y=std::clamp(p.y,62.,size.height-12.)-p.y;
 CGMutablePathRef path=CGPathCreateMutable();
 CGPathMoveToPoint(path,nullptr,0,0);CGPathAddLineToPoint(path,nullptr,x,y);
 leader.path=path;CGPathRelease(path);
 path=CGPathCreateMutable();
 auto move=[&](double a,double b){CGPathMoveToPoint(path,nullptr,x+a,y-b);};
 auto line=[&](double a,double b){CGPathAddLineToPoint(path,nullptr,x+a,y-b);};
 // Palm, wrist, then individual articulated fingers.
 for(int j=0;j<4;j++){move(9*j,28);line(9*j,39);line(5+5*j,50);}
 move(0,31);line(0,0);
 move(10,30);line(10,17-15*extension);
 move(19,31);line(19,20);move(28,33);line(28,25);
 move(5,43);line(-6,34);line(-15+3*closure,27-10*closure);
 line(-24+17*closure,18-13*closure);
 outline.path=skin.path=path;CGPathRelease(path);
 skin.strokeColor=(state.dragging?NSColor.cyanColor:state.held?NSColor.systemOrangeColor:NSColor.whiteColor).CGColor;
 path=CGPathCreateMutable();
 for(int j=0;j<3;j++){move(5+9*j,24+2*j);line(5+9*j,31+2*j);}
 move(-5,34);line(2,29);line(9,32);
 crease.path=path;CGPathRelease(path);
 double r=state.held?10:7;
 CGPathRef ring=CGPathCreateWithEllipseInRect(CGRectMake(-r,-r,2*r,2*r),nullptr);
 contact.path=ring;CGPathRelease(ring);
 contact.strokeColor=skin.strokeColor;
}
@end
