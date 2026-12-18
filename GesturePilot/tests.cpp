#include "Controls.hpp"
#include <cassert>
#include <cstdio>
#include <random>
int main(){
 Accuracy check;
 for(int i=0;i<5;i++){
   auto point=Accuracy::targets[i];
   for(int j=0;j<9;j++)assert(std::hypot(point.x-Gaze::target(j).x,point.y-Gaze::target(j).y)>.05);
   if(i==2){point.x+=30./1440;point.y+=40./900;}
   for(int j=0;j<=i;j++)check.sample(point,1440,900);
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
 GPTracker t;
 auto step=[&](double gap,bool two=false,double y=.5){return t.feed({.5,y},gap,two).action;};
 for(int i=0;i<20;i++)assert(step(.1)==GPIdle);
 for(int i=0;i<4;i++)assert(step(.8)==GPIdle);
 assert(step(.8)==GPMove);
 assert(step(.2)==GPIdle && step(.8)==GPMove);
 assert(step(.2)==GPIdle && step(.2)==GPIdle && step(.2)==GPDown);
 assert(step(.4)==GPDrag && step(.6)==GPUp && step(.8)==GPMove);
 for(int i=0;i<5;i++)assert(step(.9,true)==GPIdle);
 assert(step(.9,true,.4)==GPScroll);
 assert(step(.9)==GPMove);
 step(.2);step(.2);assert(step(.2)==GPDown);
 assert(t.reset().action==GPUp && t.reset().action==GPIdle);
 std::mt19937 rng(12); bool down=false;
 for(int i=0;i<100000;i++){
   GPEvent e=rng()%80==0?t.reset():t.feed({rng()%130/100.,rng()%130/100.},rng()%100/100.,rng()%4==0);
   assert(e.p.x>=0&&e.p.x<=1&&e.p.y>=0&&e.p.y<=1);
   if(e.action==GPDown){assert(!down);down=true;}
   if(e.action==GPUp){assert(down);down=false;}
   if(e.action==GPDrag)assert(down);
   if(e.action==GPScroll)assert(!down);
   assert(down==t.held);
 }
 puts("Gesture checks and 100000 simulated frames passed");
}
