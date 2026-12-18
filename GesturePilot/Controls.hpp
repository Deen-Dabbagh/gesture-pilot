#pragma once
#include "Gesture.hpp"
#include <array>

enum class Pose { none, palm, middlePinch };
struct PoseGate {
 Pose current=Pose::none;
 double since=0;
 bool fired=false;
 bool update(Pose p,double now){
   if(current!=p){current=p;since=now;fired=false;}
   if(p==Pose::none||fired||now-since<(p==Pose::palm?.75:.28))return false;
   return fired=true;
 }
};

// Least-squares mapping of binocular pupil offsets to display coordinates.
struct Gaze {
 std::array<GPPoint,9> samples{};
 GPPoint mean{},xAxis{},yAxis{};
 bool ready=false;
 static GPPoint target(int i){return {.1+.4*(i%3),.1+.4*(i/3)};}
 GPPoint predict(GPPoint p) const {
   double x=p.x-mean.x,y=p.y-mean.y;
   return {std::clamp(.5+x*xAxis.x+y*xAxis.y,0.,1.),
           std::clamp(.5+x*yAxis.x+y*yAxis.y,0.,1.)};
 }
 bool fit(){
   ready=false;mean={};
   for(auto p:samples){mean.x+=p.x/9;mean.y+=p.y/9;}
   double xx=0,xy=0,yy=0,xu=0,xv=0,yu=0,yv=0;
   for(int i=0;i<9;i++){
     auto t=target(i);double x=samples[i].x-mean.x,y=samples[i].y-mean.y;
     xx+=x*x;xy+=x*y;yy+=y*y;
     xu+=x*(t.x-.5);xv+=x*(t.y-.5);yu+=y*(t.x-.5);yv+=y*(t.y-.5);
   }
   double det=xx*yy-xy*xy;
   if(det<1e-9||det<.08*xx*yy)return false;
   xAxis={(yy*xu-xy*yu)/det,(xx*yu-xy*xu)/det};
   yAxis={(yy*xv-xy*yv)/det,(xx*yv-xy*xv)/det};
   double error=0;
   for(int i=0;i<9;i++){
     auto p=predict(samples[i]),t=target(i);
     error+=std::hypot(p.x-t.x,p.y-t.y);
   }
   ready=error/9<.19;return ready;
 }
};

// Advance only while the camera supplies usable, consecutive frames.
struct TargetCapture {
 static constexpr double settle=2, hold=1.5, timeout=18, feedback=.65;
 double start=0,previous=0,elapsed=0,saved=0;
 int count=0;
 GPPoint sum{};
 bool expired(double now)const{return !saved&&now-start>=timeout;}
 double progress()const{return std::min(1.,elapsed/hold);}
 bool feed(GPPoint p,bool valid,double now){
   if(saved||expired(now)||now-start<settle)return false;
   if(!valid){previous=0;return false;}
   if(previous&&now>previous&&now-previous<.4)elapsed+=now-previous;
   previous=now;sum.x+=p.x;sum.y+=p.y;count++;
   if(elapsed<hold||count<8)return false;
   saved=now;return true;
 }
 GPPoint average()const{return {sum.x/count,sum.y/count};}
};

// Independent locations. Never feed these observations back into Gaze::fit.
struct Accuracy {
 static constexpr GPPoint targets[]={{.28,.28},{.74,.65},{.31,.76},{.69,.22},{.52,.61}};
 static constexpr int total=5;
 double distance=0,worst=0,localSum=0;
 int frames=0,inside=0,completed=0;
 GPPoint filtered{};
 void sample(GPPoint prediction,double width,double height){
   if(completed>=total)return;
   if(!frames)filtered=prediction;
   else {
     filtered.x+=.2*(prediction.x-filtered.x);
     filtered.y+=.2*(prediction.y-filtered.y);
   }
   auto t=targets[completed];
   double d=std::hypot((filtered.x-t.x)*width,(filtered.y-t.y)*height);
   localSum+=d;frames++;
 }
 void finish(){
   if(!frames||completed>=total)return;
   double error=localSum/frames;
   distance+=error;worst=std::max(worst,error);
   if(error<=22)inside++;
   completed++;frames=0;localSum=0;
 }
 double mean()const{return completed?distance/completed:0;}
};
