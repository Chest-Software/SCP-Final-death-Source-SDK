// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "hollow.h"
namespace SolidOps {
inline bool rect(const Obj &o){
    if(o.child<0||o.disp||o.hidden||o.faces.size()!=6)return false;
    for(auto &f:o.faces)if(qMax(qAbs(f.normal.x()),qMax(qAbs(f.normal.y()),qAbs(f.normal.z())))<.999999f)return false;
    return true;
}
inline QList<V> corners(const Obj &o){
    QList<V> points;
    for(auto &f:o.faces)for(auto p:f.poly){
        bool seen=false;for(auto q:std::as_const(points))if((p-q).lengthSquared()<.0004f){seen=true;break;}
        if(!seen)points.append(p);
    }
    return points;
}
// Rebuild supporting planes of a convex hull. Reuse texture axes and side IDs
// for unchanged planes; a diagonal split needs one additional side ID.
inline Node reshape(const Obj &o,const Node &source,int face,V point,V shift){
    if(o.disp||o.hidden||o.child<0||shift.isNull())return {};
    Node result=source;
    if(face>=0){
        auto &f=o.faces.at(face);
        result.kids[f.side]=Hollow::offset(source.kids.at(f.side),shift);
        if(!Hollow::clean(result)||result.kids.size()!=source.kids.size())return {};
    }else{
        auto points=corners(o);if(points.size()>32)return {};
        bool moved=false;
        for(auto &p:points)if((p-point).length()<.02f){p+=shift;moved=true;break;}
        if(!moved)return {};
        result.kids.removeIf([](const Node &n){return n.kind=="side";});
        QList<V> normals;QList<float> distances;QSet<int> used;
        int count=points.size();
        for(int i=0;i<count;i++)for(int j=i+1;j<count;j++)for(int k=j+1;k<count;k++){
            V a=points.at(i),b=points.at(j),c=points.at(k),n=cross(c-a,b-a).normalized();
            if(n.isNull())continue;
            bool pos=false,neg=false;
            for(V p:std::as_const(points)){float d=dot(n,p-a);pos|=d>.015f;neg|=d<-.015f;if(pos&&neg)break;}
            if(pos==neg)continue;
            if(pos){std::swap(b,c);n=-n;}
            float d=dot(n,a);bool known=false;
            for(int m=0;m<normals.size();m++)if((normals[m]-n).length()<.0001f&&qAbs(distances[m]-d)<.02f){known=true;break;}
            if(known)continue;
            normals.append(n);distances.append(d);
            float best=-2;int index=-1;
            for(auto &f:o.faces){
                float score=dot(f.normal,n);
                if(score>best){best=score;index=f.side;}
            }
            if(index<0)return {};
            Node side=source.kids.at(index);side.set("plane",plane(a,b,c));
            if(used.contains(index))side.drop("id");
            used.insert(index);result.kids.append(side);
        }
        if(!Hollow::clean(result))return {};
        Obj check;check.build(result,{});auto verts=corners(check);
        if(verts.size()!=points.size())return {};
        for(V p:std::as_const(points)){
            bool found=false;for(V q:std::as_const(verts))if((p-q).length()<.1f){found=true;break;}
            if(!found)return {};
        }
    }
    return result;
}
struct Gap{V a,b;int other;};
inline QList<Gap> gaps(const Scene &scene,int id,Box box,float limit=4){
    QList<Gap> out;
    for(int i=0;i<scene.objs.size()&&out.size()<40;i++){
        const auto &o=scene.objs.at(i);if(i==id||!rect(o))continue;
        for(int k=0;k<3;k++){
            int u=(k+1)%3,v=(k+2)%3;
            float lo=qMax(box.lo[k],o.box.lo[k]),hi=qMin(box.hi[k],o.box.hi[k]);
            if(lo-hi<.01f||lo-hi>limit)continue;
            V a,b;
            bool overlap=true;
            for(int j:{u,v}){
                float x=qMax(box.lo[j],o.box.lo[j]),y=qMin(box.hi[j],o.box.hi[j]);
                if(y-x<.1f){overlap=false;break;}a[j]=b[j]=(x+y)*.5f;
            }
            a[k]=hi;b[k]=lo;if(overlap)out.append({a,b,i});
        }
    }
    return out;
}
}
