// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "model.h"

struct LeakSite{
    V at,dir,a,b;
    int object=-1,face=-1,other=-1,opposite=-1;
    float score=1e9f;
    QString text;
};
static QString faceRef(const Scene &s,int i,int j){
    const auto &o=s.objs.at(i);
    const auto &n=o.node(s.doc);
    int parent=o.faces.at(j).parent;
    return display((parent<0?n:n.kids.at(parent)).get("id")+" / "+o.side(s.doc,j).get("id"));
}
// LIN vertices are portal centers, ordered from the void to the occupant.
// Measure clearances on the actual finite polygons, not on brush bounding boxes.
static QList<LeakSite> locateLeaks(const Scene &s,const QList<V> &path){
    struct Hit{int obj,face;V normal,pt;float d;};
    QList<LeakSite> result;
    QHash<QString,int> seen;
    auto add=[&](LeakSite site,QString key){
        if(!seen.contains(key)){seen.insert(key,result.size());result.append(site);}
        else if(site.other>=0){
            // Prefer a cross section through the middle of a wall over a portal at its edge.
            auto &old=result[seen.value(key)];
            V center=(s.objs.at(site.object).center()+s.objs.at(site.other).center())*.5f;
            if((site.at-center).lengthSquared()<(old.at-center).lengthSquared())old=site;
        }
    };
    QList<int> brushes;
    for(int i=0;i<s.objs.size();i++){
        const auto &o=s.objs.at(i);
        if(!o.point&&!o.hidden&&o.box.valid())brushes.append(i);
    }
    for(int k=1;k<path.size();k++){
        V start=path[k-1],end=path[k],delta=end-start,dir=delta.normalized();
        if(dir.isNull())continue;
        QList<Hit> hits[3];
        for(int i:std::as_const(brushes)){
            const auto &o=s.objs.at(i);
            bool world=o.child>=0&&!o.disp;
            if(!world){
                float t=1;
                if(!o.box.ray(start,delta,t))continue;
                for(int j=0;j<o.faces.size();j++){
                    const auto &f=o.faces.at(j);
                    float den=dot(f.normal,delta);
                    if(qAbs(den)<.00001f)continue;
                    float u=(f.d-dot(f.normal,start))/den;
                    V at=start+delta*u;
                    if(u<0||u>1||!f.hit(at))continue;
                    auto ref=faceRef(s,i,j);
                    QString cls=o.disp?"displacement":display(o.cls);
                    float rank=(o.disp||o.cls=="func_detail")?12.f:300.f;
                    add({at,dir,at,at,i,j,-1,-1,rank,QString("Путь пересекает %1 · браш / грань %2").arg(cls,ref)},ref);
                }
                continue;
            }
            for(int sample=0;sample<3;sample++){
                V p=start+delta*(.5f*sample);
                bool tooFar=false;
                for(int n=0;n<3;n++)if(p[n]<o.box.lo[n]-512||p[n]>o.box.hi[n]+512){tooFar=true;break;}
                if(tooFar)continue;
                for(int j=0;j<o.faces.size();j++){
                    const auto &f=o.faces.at(j);
                    float d=dot(f.normal,p)-f.d;
                    if(d<.001f||d>512||qAbs(dot(f.normal,dir))>.8f)continue;
                    V q=p-f.normal*d;
                    if(f.hit(q))hits[sample].append({i,j,f.normal,q,d});
                }
            }
        }
        for(auto &list:hits){
            std::sort(list.begin(),list.end(),[](auto &a,auto &b){return a.d<b.d;});
            QList<Hit> nearest;
            for(const auto &h:std::as_const(list)){
                bool blocked=false;
                for(const auto &a:std::as_const(nearest))if(dot(a.normal,h.normal)>.999999f){blocked=true;break;}
                if(blocked)continue;
                for(const auto &a:std::as_const(nearest)){
                    if(a.obj==h.obj||dot(a.normal,h.normal)>-.999999f)continue;
                    float width=a.d+h.d;
                    QString left=faceRef(s,a.obj,a.face),right=faceRef(s,h.obj,h.face);
                    auto text=QString("Просвет %1 ед. · браш / грань %2 и %3").arg(width,0,'g',6).arg(left,right);
                    add({(a.pt+h.pt)*.5f,dir,a.pt,h.pt,a.obj,a.face,h.obj,h.face,width,text},
                        qMin(left,right)+"|"+qMax(left,right));
                }
                nearest.append(h);
            }
        }
    }
    std::stable_sort(result.begin(),result.end(),[](auto &a,auto &b){return a.score<b.score;});
    if(result.isEmpty()&&path.size()>1){
        V p=path[path.size()/2];
        result.append({p,(path.last()-path.first()).normalized(),p,p,-1,-1,-1,-1,0,
                       "На пути нет однозначной пары стен. Проверь открытые края и положение сущности."});
    }
    return result;
}

struct MapIssue{int object,face;QString text;bool error=false;};
static QList<MapIssue> inspectMap(const Scene &s,const Materials &db){
    QList<MapIssue> issues;
    QSet<B> ids,targets,missing;
    int starts=0,world=0;
    for(auto &o:s.objs)if(!o.hidden&&!o.name.isEmpty())targets.insert(o.name.toLower());
    for(int i=0;i<s.objs.size();i++){
        const auto &o=s.objs.at(i);if(o.hidden)continue;
        const auto &n=o.node(s.doc);
        auto report=[&](QString text,bool fatal=false,int j=-1){issues.append({i,j,text,fatal});};
        if(o.id.isEmpty()||ids.contains(o.id))report("Пустой или повторный ID объекта");
        ids.insert(o.id);
        if(o.child>=0&&!o.disp)world++;
        if(o.cls.startsWith("info_player_"))starts++;
        if(n.kind=="entity"&&n.get("classname").trimmed().isEmpty())report("Не задан класс сущности",true);
        if(!o.point&&(!o.box.valid()||o.faces.size()<4))report("Браш не образует замкнутый объём",true);
        if(o.box.valid())for(int k=0;k<3;k++)if(o.box.lo[k]<-16384||o.box.hi[k]>16384){report("Границы объекта вне ±16384");break;}
        if(o.cls.startsWith("prop_")&&o.model.isEmpty())report("Не указана модель");
        else if(o.model.endsWith(".mdl")&&!db.files.contains(o.model))report("Модель не найдена в каталоге Mallet: "+display(o.model));
        for(auto &kv:n.find("connections").kv){
            auto target=kv.val.split(char(27)).first().split(',').first().trimmed().toLower();
            if(!target.isEmpty()&&!target.startsWith('!')&&!target.contains('*')&&!targets.contains(target))
                report("Не найдена цель "+display(kv.key)+" → "+display(target));
        }
        for(int j=0;j<o.faces.size();j++){
            auto &f=o.faces.at(j);
            if(f.mat.isEmpty())report("Грань без материала",true,j);
            else if(!missing.contains(f.mat)&&!db.files.contains(f.mat+".vmt")){
                missing.insert(f.mat);report("Материал не найден в каталоге Mallet: "+display(f.mat),false,j);
            }
            if(qAbs(dot(cross(f.u,f.v),f.normal))<1e-8f)report("Некорректные оси текстуры",false,j);
        }
    }
    if(!world)issues.prepend({-1,-1,"Нет брашей мира для герметичной оболочки",true});
    if(!starts)issues.append({-1,-1,"Нет точки старта info_player_*"});
    return issues;
}
