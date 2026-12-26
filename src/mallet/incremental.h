// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "bake.h"

namespace FastMap {
inline B digest(const B &bytes){return QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex();}

// Preserve brush model ordering. Unknown classes may affect VBSP and must
// invalidate the geometry pass, even if represented by a point in Mallet.
inline int entityLimit(const QString &tool){
    const auto expected=readFile(QFileInfo(tool).absolutePath()+"/vbsp.32768.sha256").trimmed();
    return expected.size()==64&&digest(readFile(tool))==expected?32768:8192;
}
struct Stamp {
    B geometry,entities,props;
    int count=0,limit=8192;
    Stamp(const Node &doc,QString game,QString tool,int scale){
        QCryptographicHash fixed(QCryptographicHash::Sha256),dynamic(QCryptographicHash::Sha256),models(QCryptographicHash::Sha256);
        QFileInfo exe(tool);
        limit=entityLimit(tool);
        fixed.addData((game+"\n"+tool+"\n"+QString::number(exe.lastModified().toMSecsSinceEpoch())+"\n"+QString::number(scale)).toUtf8());
        for(const Node &n:doc.kids){
            B c=n.get("classname").toLower();
            if(n.kind=="entity")++count;
            auto *part=&fixed;
            if(n.kind=="entity"&&n.index("solid")<0&&n.index("hidden")<0){
                if(c=="prop_static"||c=="static_prop")part=&models;
                else if(c.startsWith("info_player_")||c.startsWith("logic_")||c.startsWith("npc_")||
                        c=="info_target"||c=="prop_dynamic"||c=="prop_physics"||c=="light_dynamic"||
                        c=="ambient_generic"||c=="point_template"||c=="math_counter")part=&dynamic;
            }
            part->addData(n.data());
        }
        geometry=fixed.result().toHex();entities=dynamic.result().toHex();props=models.result().toHex();
    }
    B record(const B &bsp)const{return "Mallet1\n"+digest(bsp)+"\n"+geometry+"\n"+entities+"\n"+props;}
    QString mode(const B &record,const B &bsp)const{
        auto fields=record.split('\n');
        if(count>=limit-1||fields.size()!=5||fields[0]!="Mallet1"||fields[2]!=geometry||
           lumpSize(bsp,0)<=0||fields[1]!=digest(bsp))return {};
        bool ent=fields[3]!=entities,prop=fields[4]!=props;
        if(ent&&prop)return {};
        return ent?"-onlyents":prop?"-onlyprops":"skip";
    }
};

// Reject tools which silently recompiled the map instead of patching it.
// Compare payloads, since rewriting the header can relocate entire lumps.
inline bool preserved(const B &before,const B &after){
    if(before.left(8)!=after.left(8))return false;
    for(int i:{1,3,4,5,8,14,15,53,54}){
        int len=lumpSize(before,i);
        if(len<0||len!=lumpSize(after,i))return false;
        auto lump=[i,len](const B &data){
            return QByteArrayView(data).sliced(u32(data.constData()+8+16*i),len);
        };
        if(len&&lump(before)!=lump(after))return false;
    }
    return true;
}

inline bool overlaps(const Box &a,const Box &b){
    for(int i=0;i<3;++i)if(a.hi[i]<b.lo[i]||a.lo[i]>b.hi[i])return false;
    return a.valid()&&b.valid();
}
inline Box expanded(Box area,int margin){
    V pad(margin,margin,margin);area.lo-=pad;area.hi+=pad;return area;
}
inline bool bakedLight(const Obj &o){
    return o.cls=="light"||o.cls=="light_spot"||o.cls=="light_environment";
}
inline Box changes(const Scene &before,const Scene &now){
    QHash<B,const Obj*> old;
    Box area;
    auto add=[&](const Obj &o){if(o.box.valid()){area.add(o.box.lo);area.add(o.box.hi);}};
    for(const auto &o:before.objs)if(!o.hidden){
        if(old.contains(o.id))add(*old.value(o.id));
        old.insert(o.id,&o);
    }
    for(const auto &o:now.objs)if(!o.hidden){
        auto prev=old.take(o.id);
        if(prev){
            const auto &a=prev->node(before.doc),&b=o.node(now.doc);
            if((&a==&b)||(a.kind==b.kind&&a.kids.constData()==b.kids.constData()&&a.kv.constData()==b.kv.constData())||
                a.data()==b.data())continue;
        }
        add(o);if(prev)add(*prev);
    }
    for(auto prev:old)add(*prev);
    return area;
}

// Keep whole intersecting brushes (including displacements) and seal the
// actual extents of the subset. Never insert these walls into the source VMF.
inline QString region(const Scene &src,Box area,int margin,Scene &out,QString &description){
    if(!area.valid())return "Нет локальных изменений. Выдели объекты для проверки участка.";
    area=expanded(area,margin);
    out={};out.nextId=src.nextId;out.resolver=src.resolver;
    Node world=src.doc.find("world");world.kids.clear();
    out.doc.kids={src.doc.find("versioninfo"),world};
    if(out.doc.kids.first().kind.isEmpty())out.doc.kids.removeFirst();
    Box bounds;int kept=0,lights=0;bool start=false;
    for(const auto &o:src.objs){
        if(o.hidden||!overlaps(area,o.box))continue;
        out.insert(o.node(src.doc));++kept;if(bakedLight(o))++lights;
        bounds.add(o.box.lo);bounds.add(o.box.hi);
        start|=o.cls.startsWith("info_player_");
    }
    if(!kept)return "В области нет объектов. Увеличь отступ.";
    const V space(96,96,128),wall(16,16,16);
    V lo=bounds.lo-space,hi=bounds.hi+space;
    for(int k=0;k<3;++k){
        lo[k]=std::floor(lo[k]);hi[k]=std::ceil(hi[k]);
        if(lo[k]<-16368||hi[k]>16368)return "Оболочка выходит за пределы Source. Выбери участок дальше от края.";
    }
    for(int k=0;k<3;++k){
        V a=lo-wall,b=hi+wall;
        b[k]=lo[k];out.insert(out.block(a,b,"tools/toolsnodraw",.25f));
        b[k]=hi[k]+16;a[k]=hi[k];out.insert(out.block(a,b,"tools/toolsnodraw",.25f));
    }
    description=QString("Участок %1 … %2 · отступ %3 · объектов %4 из %5")
        .arg(display(str(area.lo)),display(str(area.hi))).arg(margin).arg(kept).arg(src.objs.size());
    description+=QString(" · источников света %1").arg(lights);
    if(!lights)description+=" · нет статического света, увеличь отступ или добавь light";
    if(!start){
        V spawn=area.center();spawn.setZ(bounds.hi.z()+8);
        // Prefer a nearby walkable top with standing clearance.
        float best=1e30f;
        for(const auto &floor:src.objs)if(!floor.hidden&&floor.child>=0&&overlaps(area,floor.box)){
            V p=area.center();bool fits=true;
            for(int k=0;k<2;++k){
                if(floor.box.size()[k]<40){fits=false;break;}
                p[k]=qBound(floor.box.lo[k]+20,p[k],floor.box.hi[k]-20);
            }
            if(!fits)continue;
            p.setZ(floor.box.hi.z()+4);
            float score=(p-area.center()).lengthSquared();if(score>=best)continue;
            Box hull{p-V(16,16,0),p+V(16,16,72)};
            for(const auto &o:src.objs)if(!o.hidden&&!o.point&&overlaps(hull,o.box)){fits=false;break;}
            if(fits){best=score;spawn=p;}
        }
        out.insert(out.entity("info_player_start",spawn));
        description+=" · временный старт "+display(str(spawn));
    }
    out.index();return {};
}
}
