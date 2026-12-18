#include "Tracking.hpp"
#include "Overlay.hpp"
#include <cassert>
#include <cstdio>
#include <random>
static void testTracking(){
 Gaze base;
 for(int i=0;i<9;i++)base.samples[i]=Gaze::target(i);
 assert(base.fit());
 GazeModel model,perfect,missing;
 // Check linear interpolation against the observation path at 4K.
 for(int i=0;i<GazeModel::segments;i++){
   double dt=GazeModel::duration/GazeModel::segments;
   auto a=GazeModel::path(i*dt),b=GazeModel::path((i+1)*dt);
   auto t=GazeModel::path((i+.5)*dt);
   assert(std::hypot(((a.x+b.x)/2-t.x)*3840,((a.y+b.y)/2-t.y)*2160)<.1);
 }
 missing.observe(0,{});
 missing.observe(23,{});
 assert(missing.train.empty()&&missing.check.empty()&&!missing.fit(base));
 for(int i=0;i<600;i++){
   double t=i/30.;
   auto target=GazeModel::path(t);
   auto biased=GPPoint{target.x+.018,target.y-.009};
   model.observe(t+1.15,biased);
   perfect.observe(t+1.15,target);
   if(t<10)missing.observe(t+1.15,biased);
 }
 assert(model.train.size()>270&&model.check.size()>270);
 assert(missing.check.empty()&&!missing.fit(base));
 assert(!perfect.fit(base));
 assert(model.fit(base));
 double loss=0;
 for(auto s:model.check)loss+=GazeModel::error(model.predict(s.input),s.target);
 assert(loss/model.check.size()<.019);
 auto frozen=model.predict({.5,.5});
 model.check.clear();
 assert(model.predict({.5,.5}).x==frozen.x);
 HybridAim aim;
 GPPoint tip{.4,.3},look{.65,.75};
 assert(aim.update(tip,look,0).x==look.x);
 aim.lock(tip,look,1);
 assert(aim.update(tip,{0,0},1.03).x==look.x);
 auto moved=aim.update({.5,.2},{0,0},1.06);
 assert(moved.x>look.x&&moved.y<look.y);
 assert(aim.update({1,1},{},2).x==1);
 aim={};
 assert(aim.update(tip,{.1,.1},3).x==.1);
 puts("Pursuit split, neural selection, fallback and hybrid aiming passed");
}
static void testIndexTracking(){
 for(int fps:{15,30,60}){
   GPTracker t;
   std::mt19937 rng(42);std::normal_distribution<double> noise(0,.004);
   double sum=0,lag=0;
   for(int j=0;j<fps*12;j++){
     double time=j/double(fps),x=.5+.64*.25*std::sin(4*std::max(0.,time-6));
     auto p=t.feed({x+noise(rng),.5+noise(rng)},.8,false,time).p;
     if(j>=fps&&j<fps*6)sum+=std::pow(p.x-.5,2)+std::pow(p.y-.35/.65,2);
     if(j>=fps*6)lag+=std::abs(p.x-(x-.18)/.64);
   }
   assert(sqrt(sum/(5*fps))<.0042&&lag/(6*fps)<.02);
 }
 IndexGuide guide;
 guide.update({.5,.5},{.5,.55},true,1);
 assert(guide.update({.8,.5},{.5,.55},true,1.03).x==.5);
 assert(guide.update({.6,.5},{.6,.55},true,1.06).x==.6);
 assert(guide.update({.7,.5},{},false,1.09).x==.7);
 GPTracker t;
 for(int j=0;j<5;j++)t.feed({.5,.5},.8,false,j*.03);
 t.feed({.5,.5},.2,false,.15);
 assert(t.coast(.2)&&t.closed==0&&!t.held);
 assert(t.move({.65,.5},.2).x>.5&&!t.coast(.32));
 for(int j=0;j<3;j++)t.feed({.5,.5},.2,false,.34+j*.03);
 assert(t.held&&!t.coast(.41)&&t.reset().action==GPUp);
 puts("Index jump rejection, dropout safety and 15/30/60 fps trajectories passed");
}
static void testPinchAnchor(){
 for(double x:{.19,.5,.81}){
   GPTracker t;
   GPPoint palm{.45,.5};
   double now=1;
   auto frame=[&](double gap,GPPoint tip){
     return t.feed(tip,gap,false,now+=.03,nullptr,&palm);
   };
   for(int j=0;j<5;j++)frame(.8,{x,.5});
   auto start=t.cursor;
   assert(frame(.5,{1,0}).action==GPIdle);
   for(int j=0;j<3;j++)frame(.2,{0,1});
   assert(t.held&&t.cursor.x==start.x&&t.cursor.y==start.y);
   assert(t.freezeLoss(now+.1)&&!t.freezeLoss(now+.16));
   assert(frame(.25,{1,0}).action==GPIdle&&!t.dragging);
   palm.y+=.075;
   auto drag=frame(.25,{0,1});
   assert(drag.action==GPDrag&&drag.p.y>start.y&&drag.p.x==start.x);
   assert(frame(.7,{1,0}).action==GPUp);
   auto open=frame(.8,{0,1});
   assert(open.p.x==drag.p.x&&open.p.y==drag.p.y);
 }
 puts("Pinch edge anchors, fingertip occlusion, palm drag and release passed");
}
static void testGazeFilter(){
 for(int fps:{15,30,60}){
   GazeFilter f;
   std::mt19937 rng(47);
   std::normal_distribution<double> noise(0,.035);
   double oldError=0,newError=0;
   GPPoint old{.5,.5};
   auto error=[](GPPoint p){return std::hypot(p.x-.5,p.y-.5);};
   f.update(old,0);
   for(int i=1;i<=fps*30;i++){
     GPPoint p{.5+noise(rng),.5+noise(rng)};
     old.x+=.2*(p.x-old.x);old.y+=.2*(p.y-old.y);
     auto out=f.update(p,double(i)/fps);
     oldError+=error(old);newError+=error(out);
   }
   assert(newError<oldError);
   printf("%d fps mean fixation error %.5f -> %.5f\n",fps,oldError/(fps*30),newError/(fps*30));
   f={};f.update({.5,.5},0);
   assert(error(f.update({1,0},1./fps))==0);
   assert(error(f.update({.5,.5},2./fps))==0);
   for(int i=3;i<fps*2;i++){
     auto p=f.update({.85,.25},double(i)/fps);
     if(std::hypot(p.x-.85,p.y-.25)<.04){
       assert(double(i-2)/fps<=.30);
       printf("Shift settled after %.0f ms\n",1000.*(i-2)/fps);
       break;
     }
   }
   assert(std::hypot(f.shown.x-.85,f.shown.y-.25)<.04);
 }
 GazeFilter blink;
 blink.update({.4,.6},1);
 assert(blink.recentFixation(1.2));
 assert(blink.update({1,0},1.2).x==.4);
 assert(!blink.recentFixation(1.5));
 assert(blink.update({.1,.8},1.5).x==.1);
}
int main(){
 testGazeFilter();
 testPinchAnchor();
 testIndexTracking();
 auto edge=previewPoint({0,0},16./9,296,222,true);
 assert(edge.x==296&&std::abs(edge.y-27.75)<1e-6);
 auto corner=previewPoint({1,1},4./3,296,222,false);
 assert(corner.x==296&&corner.y==222);
 assert(previewPoint({0,0},1,296,222,false).x==37);
 puts("Preview mirroring and aspect-fit checks passed");
 testTracking();
 Accuracy check;
 for(int i=0;i<5;i++){
   auto point=Accuracy::targets[i];
   for(int j=0;j<9;j++)assert(std::hypot(point.x-Gaze::target(j).x,point.y-Gaze::target(j).y)>.05);
   if(i==2){point.x+=30./1440;point.y+=40./900;}
   for(int j=0;j<=i;j++)check.sample(point,1440,900,j/30.);
   check.finish();
 }
 assert(std::abs(check.mean()-10)<1e-7&&std::abs(check.worst-50)<1e-7&&check.inside==4);
 puts("Five independent targets and known 50-point offset passed");
 TargetCapture c{10};
 for(int i=0;i<200;i++)assert(!c.feed({1,1},true,10+i*.01));
 assert(c.count==0);
 for(int i=0;i<9;i++)assert(!c.feed({.25,.5},true,12+i*.1));
 double before=c.progress();
 assert(!c.feed({},false,13));
 assert(!c.feed({.25,.5},true,16));
 assert(c.progress()==before);
 for(int i=1;i<=9;i++)c.feed({.25,.5},true,16+i*.1);
 assert(c.saved&&c.progress()==1&&c.average().x==.25);
 assert(!c.feed({},true,17.1)&&!c.expired(30));
 c=TargetCapture{20};
 assert(!c.saved&&!c.progress()&&!c.expired(37.9)&&c.expired(38));
 assert(!c.feed({},true,38));
 puts("Calibration settling, tracking loss, capture, restart and timeout passed");
 PoseGate gate;
 assert(!gate.update(Pose::palm,0));
 assert(!gate.update(Pose::none,.7));
 assert(!gate.update(Pose::palm,.8));
 assert(gate.update(Pose::palm,1.6));
 assert(!gate.update(Pose::palm,2.0));
 assert(!gate.update(Pose::middlePinch,2.2));
 assert(gate.update(Pose::middlePinch,2.51));
 assert(!gate.update(Pose::middlePinch,3));
 Gaze g;
 assert(!g.fit());
 for(int i=0;i<9;i++){
   auto p=Gaze::target(i);
   g.samples[i]={.13-.2*p.x+.01*p.y,.04-.08*p.y};
 }
 assert(g.fit());
 auto p=g.predict({.13-.2*.3+.01*.6,.04-.08*.6});
 assert(std::abs(p.x-.3)<1e-6&&std::abs(p.y-.6)<1e-6);
 for(int i=0;i<9;i++)g.samples[i]={i*.002,i*.003};
 assert(!g.fit());
 puts("Pose gating and nine-point calibration checks passed");
 HeadMotion motion;
 for(int i=0;i<9;i++)g.samples[i]=Gaze::target(i);
 assert(motion.fit(g)&&!motion.enabled);
 for(int i=0;i<9;i++){
   for(int j=0;j<32;j++){
     double x=(j%2?.04:-.04),y=(j%4<2?.03:-.03);
     motion.add(i,{g.samples[i].x+.2*x,g.samples[i].y-.1*y},{x,y});
   }
 }
 assert(motion.fit(g)&&motion.enabled);
 auto fixed=motion.correct({.008,-.003},{.04,.03});
 assert(std::abs(fixed.x)<.001&&std::abs(fixed.y)<.001);
 assert(std::abs(motion.correct({},{1,1}).x)<=.025);
 OneEuro filter;
 filter.update({.5,.5},0);
 for(int i=1;i<=60;i++){
   auto q=filter.update({i%2?.505:.495,.5},i/30.);
   assert(std::abs(q.x-.5)<.002);
 }
 assert(filter.update({.95,.5},2.033).x>.8);
 assert(filter.update({.1,.5},3).x==.1);
 puts("Synthetic head drift, calibration fallback and adaptive smoothing passed");
 GPTracker t;
 double now=0;
 auto step=[&](double gap,bool two=false,double y=.5){return t.feed({.5,y},gap,two,now+=.033).action;};
 for(int i=0;i<20;i++)assert(step(.1)==GPIdle);
 for(int i=0;i<4;i++)assert(step(.8)==GPIdle);
 assert(step(.8)==GPMove);
 assert(step(.2)==GPIdle && step(.8)==GPMove);
 assert(step(.2)==GPIdle && step(.2)==GPIdle && step(.2)==GPDown);
 auto anchor=t.cursor;
 assert(step(.4,false,.505)==GPIdle&&t.cursor.y==anchor.y);
 assert(step(.4,false,.6)==GPDrag&&t.cursor.y>anchor.y);
 assert(step(.6)==GPUp && step(.8)==GPMove);
 for(int i=0;i<5;i++)assert(step(.9,true)==GPIdle);
 assert(step(.9,true,.4)==GPScroll);
 assert(step(.9)==GPMove);
 step(.2);step(.2);assert(step(.2)==GPDown);
 assert(t.reset().action==GPUp && t.reset().action==GPIdle);
 GPPoint aim{.25,.6};
 auto gazeStep=[&](double gap){return t.feed({},gap,false,now+=.033,&aim);};
 for(int i=0;i<5;i++)gazeStep(.8);
 aim.x=.3;
 gazeStep(.2);gazeStep(.2);
 assert(gazeStep(.2).p.x==.25&&t.held);
 aim.x=.305;
 assert(gazeStep(.2).action==GPIdle);
 aim.x=1;
 assert(gazeStep(.2).p.x==1&&t.dragging);
 assert(t.reset().action==GPUp);
 std::mt19937 rng(12); bool down=false;
 for(int i=0;i<100000;i++){
   GPEvent e=rng()%80==0?t.reset():t.feed({rng()%130/100.,rng()%130/100.},rng()%100/100.,rng()%4==0,now+=.033);
   assert(e.p.x>=0&&e.p.x<=1&&e.p.y>=0&&e.p.y<=1);
   if(e.action==GPDown){assert(!down);down=true;}
   if(e.action==GPUp){assert(down);down=false;}
   if(e.action==GPDrag)assert(down);
   if(e.action==GPScroll)assert(!down);
   assert(down==t.held);
 }
 puts("Gesture checks and 100000 simulated frames passed");
}
