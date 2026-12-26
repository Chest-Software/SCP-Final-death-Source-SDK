// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "model.h"

namespace Hollow {
inline Node offset(Node side,V shift,bool reverse=false){
    auto p=numbers(side.get("plane"));
    V a(p[0],p[1],p[2]),b(p[3],p[4],p[5]),c(p[6],p[7],p[8]);
    if(reverse)std::swap(b,c);
    side.set("plane",plane(a+shift,b+shift,c+shift));
    return side;
}

// Discard redundant half-spaces after a split, including zero-area polygons.
// Reject a collapsed cavity before changing any part of the document.
inline bool clean(Node &solid){
    QList<Face> fs;Box bounds;geometry(solid,-1,fs,bounds);
    QSet<int> used;
    V sum;int count=0;
    for(const Face &f:fs){
        V area;
        for(int i=2;i<f.poly.size();i++)
            area+=cross(f.poly[i-1]-f.poly[0],f.poly[i]-f.poly[0]);
        if(area.lengthSquared()<.0001f)continue;
        for(V p:f.poly){sum+=p;++count;}
        used.insert(f.side);
    }
    if(used.size()<4)return false;
    V inside=sum/float(count);
    for(const Face &f:fs)if(used.contains(f.side)&&f.d-dot(f.normal,inside)<.001f)return false;
    for(int j=solid.kids.size()-1;j>=0;--j)
        if(solid.kids.at(j).kind=="side"&&!used.contains(j))solid.kids.removeAt(j);
    return true;
}

inline QList<Node> walls(const Node &brush,const QList<Face> &faces,int thickness){
    if(!thickness||faces.size()<4||faces.size()>64)return {};
    Node outer=brush,inner=brush;
    int sideCount=0;
    for(const auto &child:brush.kids)if(child.kind=="side")++sideCount;
    if(sideCount!=faces.size())return {};
    for(const Face &f:faces){
        if(thickness>0)inner.kids[f.side]=offset(brush.kids[f.side],-f.normal*thickness);
        else outer.kids[f.side]=offset(brush.kids[f.side],-f.normal*thickness);
    }
    Node cavity=inner;
    if(!clean(cavity))return {};
    // Slice from the outside in. Each later wall is bounded by the previous
    // inner planes, so adjoining walls share a seam without overlapping.
    QList<Node> result;
    for(const Face &f:faces){
        Node part=outer;
        part.kids.append(offset(inner.kids.at(f.side),{},true));
        if(!clean(part))return {};
        result.append(part);
        outer.kids[f.side]=inner.kids.at(f.side);
    }
    return result;
}
}
