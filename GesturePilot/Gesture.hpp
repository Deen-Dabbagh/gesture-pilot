#pragma once
#include <algorithm>
#include <cmath>
struct GPPoint { double x=0,y=0; };
enum GPAction { GPIdle, GPMove, GPDown, GPDrag, GPUp, GPScroll };
struct GPEvent { GPAction action; GPPoint p; int dy=0; };
struct OneEuro {
 GPPoint value{},raw{},velocity{};
 double previous=0;
 bool initialized=false;
 GPPoint update(GPPoint target,double now){
   double dt=now-previous;
   previous=now;
   if(!initialized||dt<=0||dt>.3){
     initialized=true;velocity={};raw=value=target;return value;
   }
   auto alpha=[dt](double hz){return 1./(1.+1./(6.283185307*hz*dt));};
   double k=alpha(1);
   velocity.x+=k*((target.x-raw.x)/dt-velocity.x);
   velocity.y+=k*((target.y-raw.y)/dt-velocity.y);
   raw=target;
   // Ignore small velocity estimates caused by landmark noise. Open the
   // filter quickly when the finger starts moving away from the cursor.
   double speed=std::max(0.,std::hypot(velocity.x,velocity.y)-.065);
   double distance=std::hypot(target.x-value.x,target.y-value.y);
   k=alpha(.85+std::min(26.,8*speed+70*std::max(0.,distance-.012)));
   value.x+=k*(target.x-value.x);
   value.y+=k*(target.y-value.y);
   return value;
 }
};
// Stabilize the fingertip relative to its nearest joint (DIP). A jump
// isolated to the tip must persist for a second sample before accepting it.
struct IndexGuide {
 GPPoint offset{};
 double previous=0;
 bool suspect=false;
 GPPoint update(GPPoint tip,GPPoint joint,bool confident,double now){
   if(!confident){*this={};return tip;}
   double dt=now-previous;
   GPPoint delta{tip.x-joint.x,tip.y-joint.y};
   if(!previous||dt<=0||dt>.18){offset=delta;suspect=false;}
   previous=now;
   double dx=delta.x-offset.x,dy=delta.y-offset.y;
   double change=std::hypot(dx,dy);
   if(change>.035&&!suspect)suspect=true;
   else{
     suspect=false;
     double gain=change>.02?1.:1-std::exp(-dt/.055);
     offset.x+=gain*dx;offset.y+=gain*dy;
   }
   return {joint.x+offset.x,joint.y+offset.y};
 }
};
struct GPTracker {
 double lastReliable=0,gapShown=.85,closingAt=-1,releasedAt=-1;
 GPPoint palmOrigin{};
 bool palmDrag=false;
 bool freezeLoss(double now)const{
   return ready&&(held||closed||closingAt>=0)&&now>=lastReliable&&now-lastReliable<=.14;
 }
 bool coast(double now){
   closed=spread=0;
   return ready&&!held&&!scrolling&&now>=lastReliable&&now-lastReliable<=.16;
 }
 GPPoint move(GPPoint tip,double now){
   GPPoint target{std::clamp((tip.x-.18)/.64,0.,1.),std::clamp((tip.y-.15)/.65,0.,1.)};
   auto next=filter.update(target,now);
   if(std::hypot(next.x-cursor.x,next.y-cursor.y)>.0016)cursor=next;
   return cursor;
 }
 OneEuro filter;
 GPPoint pinchOrigin{},anchor{};
 bool dragging=false;
 GPPoint cursor{};
 bool ready=false,held=false,scrolling=false;
 int open=0,closed=0,spread=0;
 double lastY=0;
 GPEvent reset(){
   GPEvent e{held?GPUp:GPIdle,cursor}; *this=GPTracker{}; return e;
 }
 // Coordinates use a mirrored, top-left origin. Distances are in palm widths.
 GPEvent feed(GPPoint tip,double gap,bool two,double now,const GPPoint *aim=nullptr,const GPPoint *palm=nullptr){
   lastReliable=now;
   gapShown=gap;
   auto unit=[](double v){return std::clamp(v,0.,1.);};
   GPPoint target{unit((tip.x-.18)/.64),unit((tip.y-.15)/.65)};
   if(aim)target=*aim;
   if(!ready){
     cursor=target;filter.update(target,now); open=gap>.55?open+1:0;
     ready=open>=5; return {ready?GPMove:GPIdle,cursor};
   }
   if(held && gap>.52){
     held=dragging=palmDrag=false;closed=0;closingAt=-1;releasedAt=now;
     filter={};filter.update(cursor,now);
     return {GPUp,cursor};
   }
   // Allow the fingers to unfold before returning to absolute pointing.
   if(!held&&now-releasedAt<.12&&gap>.52&&!two){
     closed=0;closingAt=-1;filter.update(cursor,now);
     return {GPMove,cursor};
   }
   if(gap>.55)closingAt=-1;
   if(!held && two && gap>.55){
     closed=0;
     if(++spread<4)return {GPIdle,cursor};
     if(!scrolling){scrolling=true;lastY=tip.y;}
     int dy=std::clamp(int((lastY-tip.y)*1400),-70,70);
     if(std::abs(dy)<4)return {GPIdle,cursor};
     lastY=tip.y;return {GPScroll,cursor,dy};
   }
   spread=0;scrolling=false;
   if(!held&&gap<=.55){
     if(closingAt<0)closingAt=now;
     if(gap>=.32&&now-closingAt<.18){closed=0;return {GPIdle,cursor};}
   }
   if(!held && gap<.32){
     if(++closed>=3){
       held=true;anchor=cursor;pinchOrigin=target;
       palmDrag=palm!=nullptr;if(palm)palmOrigin=*palm;
       filter={};filter.update(anchor,now);return {GPDown,cursor};
     }
     return {GPIdle,cursor};
   }
   closed=0;
   if(held&&palmDrag){
     if(!palm)return {GPIdle,cursor};
     // MCPs stay visible as the fingertip folds into the thumb.
     double dx=(palm->x-palmOrigin.x)/.64,dy=(palm->y-palmOrigin.y)/.65;
     if(!dragging&&std::hypot(dx,dy)<.028)return {GPIdle,cursor};
     dragging=true;
     cursor=filter.update({unit(anchor.x+dx),unit(anchor.y+dy)},now);
     return {GPDrag,cursor};
   }
   if(held){
     double dx=target.x-pinchOrigin.x,dy=target.y-pinchOrigin.y;
     if(!dragging&&std::hypot(dx,dy)<.015)return {GPIdle,cursor};
     dragging=true;
     // Preserve the click anchor and still allow dragging to either edge.
     auto anchored=[](double v,double start,double base){
       if(v==start)return base;
       return v<start?base*(v/start):base+(1-base)*((v-start)/(1-start));
     };
     target={unit(anchored(target.x,pinchOrigin.x,anchor.x)),
             unit(anchored(target.y,pinchOrigin.y,anchor.y))};
   }
   if(!held&&now-releasedAt<.32){
     // Blend back to the open finger rather than snapping to a noisy tip.
     double mix=unit((now-releasedAt-.12)/.2);
     target={cursor.x+mix*(target.x-cursor.x),cursor.y+mix*(target.y-cursor.y)};
     cursor=filter.update(target,now);
     return {GPMove,cursor};
   }
   if(!aim&&!held)return {GPMove,move(tip,now)};
   cursor=aim?target:filter.update(target,now);
   return {held?GPDrag:GPMove,cursor};
 }
};
