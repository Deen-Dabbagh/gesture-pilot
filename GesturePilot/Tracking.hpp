#pragma once
#include "Controls.hpp"
#include <vector>

// A session-local residual network. Inputs are the two calibrated eye
// coordinates. Learn only a bounded correction to the linear prediction.
struct GazeModel {
 struct Sample { GPPoint input,target; };
 struct Unit { double x,y,b,u=0,v=0; };
 std::array<Unit,12> hidden{};
 std::vector<Sample> train,check;
 bool enabled=false;
 static constexpr double duration=10,settling=1,responseDelay=.15;
 static constexpr int passes=2,segments=600;
 static constexpr double totalTime=settling+passes*duration+responseDelay;
 static GPPoint path(double seconds){
   double a=6.283185307*seconds/duration;
   return {.5+.38*std::sin(a),.5+.32*std::sin(2*a)};
 }
 void observe(double elapsed,GPPoint input){
   // Skip the initial settling period and leave a gap between passes.
   // One second at center plus an estimated 150 ms pursuit delay.
   double t=elapsed-(settling+responseDelay);
   if(t<0||t>=passes*duration)return;
   double phase=std::fmod(t,duration);
   if(phase<.25||phase>duration-.25)return;
   (t<duration?train:check).push_back({input,path(phase)});
 }
 GPPoint run(GPPoint p,double rate=0,GPPoint target={}){
   double x=2*p.x-1,y=2*p.y-1;
   double h[12],u=0,v=0;
   for(int i=0;i<12;i++){
     auto &w=hidden[i];
     h[i]=std::tanh(w.x*x+w.y*y+w.b);
     u+=w.u*h[i];v+=w.v*h[i];
   }
   if(rate){
     double ex=target.x-p.x-u,ey=target.y-p.y-v;
     for(int i=0;i<12;i++){
       auto &w=hidden[i];
       double d=rate*(ex*w.u+ey*w.v)*(1-h[i]*h[i]);
       w.x+=d*x;w.y+=d*y;w.b+=d;
       w.u+=rate*ex*h[i];w.v+=rate*ey*h[i];
     }
   }
   return {std::clamp(p.x+std::clamp(u,-.12,.12),0.,1.),
           std::clamp(p.y+std::clamp(v,-.12,.12),0.,1.)};
 }
 GPPoint predict(GPPoint p){return enabled?run(p):p;}
 static double error(GPPoint p,GPPoint t){return std::hypot(p.x-t.x,p.y-t.y);}
 bool fit(const Gaze &base){
   enabled=false;
   auto covered=[](const auto &set){
     int mask=0;
     for(auto s:set)mask|=1<<((s.target.x>.5)+2*(s.target.y>.5));
     return set.size()>=40&&mask==15;
   };
   if(!covered(train)||!covered(check))return false;
   for(int i=0;i<12;i++)hidden[i]={1.6*cos(i*2.4),1.6*sin(i*2.4),.6*(i%3-1)};
   for(int epoch=0;epoch<50;epoch++){
     for(size_t j=0;j<train.size();j++){
       auto s=train[(epoch%2)?train.size()-1-j:j];
       run(s.input,.007/(1+epoch*.1),s.target);
     }
     for(int i=0;i<9;i++)run(base.predict(base.samples[i]),.01,Gaze::target(i));
   }
   double before=0,after=0;
   for(auto s:check){
     before+=error(s.input,s.target);
     after+=error(run(s.input),s.target);
   }
   // Reject improvements on moving targets that spoil stationary aiming.
   double loss=0;
   for(int i=0;i<9;i++){
     auto p=base.predict(base.samples[i]),t=Gaze::target(i);
     loss+=error(run(p),t)-error(p,t);
   }
   enabled=after<.95*before&&loss<.18;
   return enabled;
 }
};

struct HybridAim {
 bool locked=false;
 GPPoint origin{},base{};
 OneEuro filter;
 void lock(GPPoint tip,GPPoint gaze,double now){
   locked=true;origin=tip;base=gaze;filter={};filter.update(base,now);
 }
 GPPoint update(GPPoint tip,GPPoint gaze,double now){
   if(!locked)return gaze;
   return filter.update({std::clamp(base.x+(tip.x-origin.x)*.85,0.,1.),
                         std::clamp(base.y+(tip.y-origin.y)*.85,0.,1.)},now);
 }
};
