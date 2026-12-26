// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "model.h"

// A draft has the same local box and transform in all projections and on commit.
struct BrushDraft {
    V size;
    QMatrix4x4 pose;
    bool valid()const{return size.x()>=.99f&&size.y()>=.99f&&size.z()>=.99f;}
    V corner(int mask)const{
        return pose*V(mask&1?size.x():0,mask&2?size.y():0,mask&4?size.z():0);
    }
    template<class F> void faces(F draw)const{
        for(auto q:std::array<std::array<int,4>,6>{{
            {0,2,3,1},{4,5,7,6},{0,1,5,4},{2,6,7,3},{0,4,6,2},{1,3,7,5}
        }}){
            draw(corner(q[0]),corner(q[1]),corner(q[2]),corner(q[3]));
        }
    }
    QString dimensions()const{return display(str(size)).replace(" "," × ")+" u";}
    static BrushDraft between(V p,V q,int normal,int sign,bool wall,float thickness,float height,float depth){
        BrushDraft d;
        q[normal]=p[normal];
        if(wall&&normal==2){
            V along=q-p;float length=along.length();
            if(length<.99f)return {};
            along/=length;
            V left=cross(axis(2),along);
            d.pose.setColumn(0,QVector4D(along,0));
            d.pose.setColumn(1,QVector4D(left,0));
            d.pose.setColumn(3,QVector4D(p-left*(thickness*.5f),1));
            d.size={length,thickness,height};
        }else{
            // In elevation, a horizontal stroke uses the preset height.
            if(wall&&q.z()==p.z())q.setZ(p.z()+height);
            q[normal]+=sign*(wall?thickness:depth);
            Box box;box.add(p);box.add(q);
            d.pose.translate(box.lo);d.size=box.size();
        }
        return d;
    }
};

// Store texture mapping separately from geometry, displacements and side IDs.
struct SurfaceStyle {
    B sourceId,u,v,rotation,lightmap;
    V normal;
    void read(const Node &side,V n){
        sourceId=side.get("id");normal=n;
        u=side.get("uaxis");v=side.get("vaxis");
        rotation=side.get("rotation","0");lightmap=side.get("lightmapscale","16");
    }
    void apply(Node &side,V to)const{
        if(normal.isNull())return;
        // Keep the original axis strings on parallel faces. Turn the UV basis
        // with a perpendicular or sloped wall so neither axis collapses.
        bool parallel=qAbs(dot(normal,to))>.99999f;
        auto map=[&](B key,const B &value){
            if(value.isEmpty())return;
            if(parallel){side.set(key,value);return;}
            auto a=numbers(value);
            V dir=QQuaternion::rotationTo(normal,to).rotatedVector(V(a[0],a[1],a[2]));
            if(!dir.isNull()&&qAbs(a[4])>.00001f)
                side.set(key,"["+str(dir)+" "+fmt(a[3])+"] "+fmt(a[4]));
        };
        map("uaxis",u);map("vaxis",v);
        side.set("rotation",rotation);side.set("lightmapscale",lightmap);
    }
};
