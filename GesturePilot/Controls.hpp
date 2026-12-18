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

// Learn pose-induced pupil drift only within fixations. Between-target
// differences include intentional eye motion and must not train this model.
struct HeadMotion {
 struct Fixation {
   int n=0;
   GPPoint pose{},eye{};
 };
 std::array<Fixation,9> dots{};
 GPPoint center{},yaw{},pitch{};
 double xx=0,xy=0,yy=0;
 GPPoint xEye{},yEye{};
 bool enabled=false;
 void add(int i,GPPoint eye,GPPoint pose){
   auto &d=dots[i];
   double x=pose.x-d.pose.x,y=pose.y-d.pose.y;
   ++d.n;
   d.pose.x+=x/d.n;d.pose.y+=y/d.n;
   d.eye.x+=(eye.x-d.eye.x)/d.n;d.eye.y+=(eye.y-d.eye.y)/d.n;
   xx+=x*(pose.x-d.pose.x);xy+=x*(pose.y-d.pose.y);yy+=y*(pose.y-d.pose.y);
   xEye.x+=x*(eye.x-d.eye.x);xEye.y+=x*(eye.y-d.eye.y);
   yEye.x+=y*(eye.x-d.eye.x);yEye.y+=y*(eye.y-d.eye.y);
 }
 GPPoint correct(GPPoint eye,GPPoint pose)const{
   if(!enabled)return eye;
   double x=pose.x-center.x,y=pose.y-center.y;
   auto shift=[&](double a,double b){return std::clamp(a*x+b*y,-.025,.025);};
   return {eye.x-shift(yaw.x,pitch.x),eye.y-shift(yaw.y,pitch.y)};
 }
 bool fit(Gaze &g){
   enabled=false;center={};
   int count=0;
   for(auto &d:dots){
     if(d.n<8)return g.fit();
     center.x+=d.pose.x/9;center.y+=d.pose.y/9;count+=d.n;
   }
   if(xx+yy<count*.0001)return g.fit();
   // Ridge regularization limits gain on weakly observed axes.
   double a=xx+.0001*count,b=yy+.0001*count,det=a*b-xy*xy;
   yaw={(b*xEye.x-xy*yEye.x)/det,(b*xEye.y-xy*yEye.y)/det};
   pitch={(a*yEye.x-xy*xEye.x)/det,(a*yEye.y-xy*xEye.y)/det};
   enabled=true;
   Gaze candidate;
   for(int i=0;i<9;i++)candidate.samples[i]=correct(dots[i].eye,dots[i].pose);
   if(candidate.fit()){g=candidate;return true;}
   enabled=false;return g.fit();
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

// Filter screen-space gaze independently of hand tracking. Reject isolated
// spikes and increase responsiveness only for sustained directional motion.
struct GazeFilter {
 GPPoint older{},recent{},value{},shown{};
 double last=0;
 bool ready=false;
 bool recentFixation(double now)const{return ready&&now>=last&&now-last<=.24;}
 GPPoint update(GPPoint sample,double now){
   double dt=now-last;
   if(!recentFixation(now)||dt<=0){
     ready=true;last=now;
     return shown=value=older=recent=sample;
   }
   last=now;
   auto median=[](double a,double b,double c){
     return std::clamp(c,std::min(a,b),std::max(a,b));
   };
   GPPoint target{median(older.x,recent.x,sample.x),median(older.y,recent.y,sample.y)};
   double dx=target.x-value.x,dy=target.y-value.y;
   double distance=std::hypot(dx,dy);
   auto along=[&](GPPoint p){
     return ((p.x-value.x)*dx+(p.y-value.y)*dy)/std::max(distance,1e-9);
   };
   double sustained=std::min({along(older),along(recent),along(sample)});
   double speed=std::clamp((sustained-.025)/.105,0.,1.);
   double gain=1-std::exp(-std::min(dt,.045)*2.4-std::min(dt,.067)*29*speed);
   older=recent;recent=sample;
   value.x+=gain*dx;value.y+=gain*dy;
   if(std::hypot(value.x-shown.x,value.y-shown.y)>.0025)shown=value;
   return shown;
 }
};

// Independent locations. Never feed these observations back into Gaze::fit.
struct Accuracy {
 static constexpr GPPoint targets[]={{.28,.28},{.74,.65},{.31,.76},{.69,.22},{.52,.61}};
 static constexpr int total=5;
 double distance=0,worst=0,localSum=0;
 int frames=0,inside=0,completed=0;
 GazeFilter filter;
 void sample(GPPoint prediction,double width,double height,double now){
   if(completed>=total)return;
   if(!frames)filter={};
   auto filtered=filter.update(prediction,now);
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
