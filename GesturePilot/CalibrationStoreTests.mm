#include "CalibrationStore.hpp"
#include <cassert>
int main(){
 @autoreleasepool{
   NSURL *dir=[[NSURL fileURLWithPath:NSTemporaryDirectory()] URLByAppendingPathComponent:NSUUID.UUID.UUIDString];
   NSURL *file=[dir URLByAppendingPathComponent:@"gaze.plist"];
   Gaze g,out;HeadMotion motion,restored;GazeModel net,result;
   assert(!CalibrationStore::load(file,@"A",out,restored,result));
   for(int i=0;i<9;i++)g.samples[i]=Gaze::target(i);
   assert(g.fit());
   for(int flags=0;flags<4;flags++){
     motion.enabled=flags&1;net.enabled=flags&2;
     motion.yaw={.2,.1};net.hidden[3]={2,1,.4,.05,-.03};
     net.train.push_back({{1,2},{3,4}});
     assert(CalibrationStore::save(file,@"A",g,motion,net));
     assert(!CalibrationStore::save(file,@"A",Gaze{},motion,net));
     assert(!CalibrationStore::load(file,@"B",out,restored,result));
     assert(CalibrationStore::load(file,@"A",out,restored,result));
     assert(out.ready&&restored.enabled==motion.enabled&&result.enabled==net.enabled&&result.train.empty());
     GPPoint eye{.4,.3},angle{.1,.1};
     auto a=net.predict(g.predict(motion.correct(eye,angle)));
     auto b=result.predict(out.predict(restored.correct(eye,angle)));
     assert(a.x==b.x&&a.y==b.y);
   }
   NSMutableDictionary *bad=[CalibrationStore::encode(@"A",g,motion,net) mutableCopy];
   bad[@"values"]=@[@1];
   assert(!CalibrationStore::decode(bad,@"A",out,restored,result));
   assert([@"broken" writeToURL:file atomically:YES encoding:NSUTF8StringEncoding error:nullptr]);
   assert(!CalibrationStore::load(file,@"A",out,restored,result));
   assert([NSFileManager.defaultManager removeItemAtURL:dir error:nullptr]);
   puts("Calibration persistence, matching, failed replacement and corrupt file checks passed");
 }
}
