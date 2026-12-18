#pragma once
#import <Foundation/Foundation.h>
#include "Tracking.hpp"

namespace CalibrationStore {
// Persist inference parameters only. Calibration observations and training
// trajectories never leave memory.
inline NSDictionary *encode(NSString *setup,const Gaze &g,const HeadMotion &m,const GazeModel &net){
 if(!setup.length||!g.ready)return nil;
 NSMutableArray *values=[NSMutableArray array];
 auto point=[&](GPPoint p){[values addObjectsFromArray:@[@(p.x),@(p.y)]];};
 point(g.mean);point(g.xAxis);point(g.yAxis);
 if(m.enabled){point(m.center);point(m.yaw);point(m.pitch);}
 if(net.enabled)for(auto w:net.hidden)
   [values addObjectsFromArray:@[@(w.x),@(w.y),@(w.b),@(w.u),@(w.v)]];
 return @{@"version":@1,@"setup":setup,@"motion":@(m.enabled),@"neural":@(net.enabled),@"values":values};
}

inline bool decode(NSDictionary *record,NSString *setup,Gaze &g,HeadMotion &m,GazeModel &net){
 if(!setup.length||![record isKindOfClass:NSDictionary.class]||
    ![record[@"version"] isEqual:@1]||![record[@"setup"] isEqual:setup])return false;
 for(NSString *key in @[@"motion",@"neural"])
   if(![record[key] isEqual:@YES]&&![record[key] isEqual:@NO])return false;
 NSArray *v=record[@"values"];
 Gaze next;HeadMotion pose;GazeModel model;
 pose.enabled=[record[@"motion"] boolValue];model.enabled=[record[@"neural"] boolValue];
 size_t count=6+(pose.enabled?6:0)+(model.enabled?5*model.hidden.size():0);
 if(![v isKindOfClass:NSArray.class]||v.count!=count)return false;
 for(NSNumber *n in v)
   if(![n isKindOfClass:NSNumber.class]||!std::isfinite(n.doubleValue)||fabs(n.doubleValue)>1e6)return false;
 NSUInteger i=0;
 auto number=[&](){return [v[i++] doubleValue];};
 auto point=[&](){return GPPoint{number(),number()};};
 next.mean=point();next.xAxis=point();next.yAxis=point();
 if(fabs(next.xAxis.x*next.yAxis.y-next.xAxis.y*next.yAxis.x)<1e-9)return false;
 if(pose.enabled){pose.center=point();pose.yaw=point();pose.pitch=point();}
 if(model.enabled)for(auto &w:model.hidden)w={number(),number(),number(),number(),number()};
 next.ready=true;
 g=next;m=pose;net=std::move(model);
 return true;
}

inline bool save(NSURL *file,NSString *setup,const Gaze &g,const HeadMotion &m,const GazeModel &net){
 NSDictionary *record=encode(setup,g,m,net);
 Gaze check;HeadMotion pose;GazeModel model;
 if(!file||!decode(record,setup,check,pose,model))return false;
 if(![NSFileManager.defaultManager createDirectoryAtURL:file.URLByDeletingLastPathComponent
    withIntermediateDirectories:YES attributes:@{NSFilePosixPermissions:@0700} error:nullptr])return false;
 NSData *data=[NSPropertyListSerialization dataWithPropertyList:record format:NSPropertyListBinaryFormat_v1_0 options:0 error:nullptr];
 return [data writeToURL:file options:NSDataWritingAtomic error:nullptr];
}
inline bool load(NSURL *file,NSString *setup,Gaze &g,HeadMotion &m,GazeModel &net){
 if(!file)return false;
 return decode([NSDictionary dictionaryWithContentsOfURL:file error:nullptr],setup,g,m,net);
}
}
