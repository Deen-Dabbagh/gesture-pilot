#pragma once
#include <algorithm>
#include <cmath>
struct GPPoint { double x=0,y=0; };
enum GPAction { GPIdle, GPMove, GPDown, GPDrag, GPUp, GPScroll };
struct GPEvent { GPAction action; GPPoint p; int dy=0; };
struct GPTracker {
 GPPoint cursor{};
 bool ready=false,held=false,scrolling=false;
 int open=0,closed=0,spread=0;
 double lastY=0;
 GPEvent reset(){
   GPEvent e{held?GPUp:GPIdle,cursor}; *this=GPTracker{}; return e;
 }
 // Coordinates use a mirrored, top-left origin. Distances are in palm widths.
 GPEvent feed(GPPoint tip,double gap,bool two){
   auto unit=[](double v){return std::clamp(v,0.,1.);};
   GPPoint target{unit((tip.x-.18)/.64),unit((tip.y-.15)/.65)};
   if(!ready){
     cursor=target; open=gap>.55?open+1:0;
     ready=open>=5; return {ready?GPMove:GPIdle,cursor};
   }
   if(held && gap>.52){held=false;closed=0;return {GPUp,cursor};}
   if(!held && two && gap>.55){
     closed=0;
     if(++spread<4)return {GPIdle,cursor};
     if(!scrolling){scrolling=true;lastY=tip.y;}
     int dy=std::clamp(int((lastY-tip.y)*1400),-70,70);
     if(std::abs(dy)<4)return {GPIdle,cursor};
     lastY=tip.y;return {GPScroll,cursor,dy};
   }
   spread=0;scrolling=false;
   if(!held && gap<.32){
     if(++closed>=3){held=true;return {GPDown,cursor};}
     return {GPIdle,cursor};
   }
   closed=0;
   double d=std::hypot(target.x-cursor.x,target.y-cursor.y);
   if(d>.004){
     double k=std::clamp(d*5,.22,.72);
     cursor.x+=k*(target.x-cursor.x); cursor.y+=k*(target.y-cursor.y);
   }
   return {held?GPDrag:GPMove,cursor};
 }
};
