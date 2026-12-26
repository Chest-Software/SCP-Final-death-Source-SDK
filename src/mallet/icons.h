// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "studio_mesh.h"

// Hammer definitions refer either to a sprite or an editor-only studio model.
// Read both from the mounted game at runtime, never insert a helper into the VMF.
class EditorIcons{
    std::shared_ptr<Materials> db;
    QHash<B,QImage> cache;
    QImage thumbnail(B name){
        auto model=db->studio(name,0,0);if(!model)return {};
        constexpr int n=96;
        QImage img(n,n,QImage::Format_ARGB32);img.fill(Qt::transparent);
        std::array<float,n*n> z;z.fill(1e9f);
        V forward=V(-.56,-.83,-.4).normalized(),right=cross(forward,axis(2)).normalized(),up=cross(right,forward);
        auto map=[&](V v){return V(dot(v,right),-dot(v,up),dot(v,forward));};
        Box r;for(auto &v:model->verts)r.add(map(v.p));
        float scale=(n-4)/qMax(.1f,qMax(r.size().x(),r.size().y()));
        auto screen=[&](V p){return (map(p)-r.center())*scale+V(n*.5f,n*.5f,0);};
        auto det=[](V a,V b){return a.x()*b.y()-a.y()*b.x();};
        for(auto &part:model->parts){
            QImage tex=db->load(part.mat,256).img;auto &ix=part.indices;
            for(int j=0;j+2<ix.size();j+=3){
                auto &a=model->verts.at(ix[j]),&b=model->verts.at(ix[j+1]),&c=model->verts.at(ix[j+2]);
                V x=screen(a.p),y=screen(b.p),w=screen(c.p),u=y-x,v=w-x;
                float denom=det(u,v);if(std::abs(denom)<.00001f)continue;
                Box bounds;bounds.add(x);bounds.add(y);bounds.add(w);
                for(int py=qMax(0,int(bounds.lo.y()));py<=qMin(n-1,int(bounds.hi.y()));py++)
                    for(int px=qMax(0,int(bounds.lo.x()));px<=qMin(n-1,int(bounds.hi.x()));px++){
                        V d=V(px+.5f,py+.5f,0)-x;
                        float i=det(d,v)/denom,k=det(u,d)/denom,l=1-i-k;
                        if(i<0||k<0||l<0)continue;
                        float depth=x.z()+i*u.z()+k*v.z();
                        if(depth>=z[py*n+px])continue;
                        auto st=a.uv*l+b.uv*i+c.uv*k;
                        auto wrap=[](float f,int size){return qBound(0,int((f-std::floor(f))*size),size-1);};
                        auto color=tex.isNull()?qRgb(206,184,144):tex.pixel(wrap(st.x(),tex.width()),wrap(st.y(),tex.height()));
                        if(qAlpha(color)<50)continue;
                        float lum=.67f+.48f*std::abs(dot((a.n*l+b.n*i+c.n*k).normalized(),forward));
                        auto shade=[&](int c){return qMin(255,int(c*lum+10));};
                        img.setPixel(px,py,qRgba(shade(qRed(color)),shade(qGreen(color)),shade(qBlue(color)),qAlpha(color)));
                        z[py*n+px]=depth;
                    }
            }
        }
        return img.scaled(48,48,Qt::KeepAspectRatio,Qt::SmoothTransformation);
    }
public:
    explicit EditorIcons(std::shared_ptr<Materials> assets):db(assets){}
    B path(const Obj &o)const{
        if(o.sprite)return o.model.chopped(4);
        if(o.helper())return o.helperPath;
        B cls=o.cls.toLower();
        return db->editorSprites.value(cls,db->files.contains("editor/"+cls+".vmt")?"editor/"+cls:B("editor/info_target"));
    }
    QImage image(const Obj &o){
        B key=path(o);
        auto it=cache.constFind(key);if(it!=cache.cend())return *it;
        QImage img=key.endsWith(".mdl")?thumbnail(key):db->load(key,64).img;
        if(img.isNull()&&!o.sprite)img=db->load("editor/info_target",64).img;
        if(img.isNull()){
            img=QImage(48,48,QImage::Format_ARGB32);img.fill(Qt::transparent);
            QPainter p(&img);p.setRenderHint(QPainter::Antialiasing);p.setPen(QPen(QColor("#b9b9b9"),2));
            p.setBrush(QColor(48,48,48,220));p.drawRoundedRect(2,2,44,44,8,8);
            p.setFont(QFont("Segoe UI",18,QFont::Bold));p.drawText(img.rect(),Qt::AlignCenter,display(o.cls.left(2).toUpper()));
        }
        cache.insert(key,img);return img;
    }
};
