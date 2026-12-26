// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "materials.h"

// Byte offsets refer to the on-disk Source layout, independent of native pointer size.
struct StudioData{
    B data;
    const char *at(qint64 offset,qint64 length)const{
        if(offset<0||length<0||offset+length>data.size())throw 1;
        return data.constData()+offset;
    }
    int i(qint64 p)const{return qFromLittleEndian<qint32>(at(p,4));}
    int count(qint64 p,int max=131072)const{int n=i(p);if(n<0||n>max)throw 1;return n;}
    int word(qint64 p)const{return u16(at(p,2));}
    float f(qint64 p)const{float v;memcpy(&v,at(p,4),4);if(!std::isfinite(v))throw 1;return v;}
    V vec3(qint64 p)const{return V(f(p),f(p+4),f(p+8));}
    B name(qint64 p)const{
        at(p,1);auto stop=data.indexOf('\0',p);if(stop<p||stop-p>1024)throw 1;
        auto s=data.mid(p,stop-p).replace('\\','/').toLower();
        while(s.startsWith('/'))s.remove(0,1);
        while(s.contains("//"))s.replace("//","/");
        return s;
    }
};
#include "pose.inl"
static StudioPtr readStudio(const Materials &db,B name,int skin,int body,B sequence){
    auto bytes=[&](B n){auto a=db.files.value(n);return a.file.isEmpty()?B():a.read(64*1024*1024);};
    StudioData mdl{bytes(name)};
    if(!mdl.data.startsWith("IDST")||mdl.i(4)<44||mdl.i(4)>49)return {};
    B base=name.chopped(4);
    StudioData vvd{bytes(base+".vvd")},vtx;
    for(B ext:QList<B>{".dx90.vtx",".dx80.vtx",".sw.vtx",".vtx"}){
        vtx.data=bytes(base+ext);
        if(vtx.data.size()>=36&&vtx.i(16)==mdl.i(8))break;
    }
    if(!vvd.data.startsWith("IDSV")||vvd.i(4)!=4||vtx.i(0)!=7||vtx.i(16)!=mdl.i(8)||vvd.i(8)!=mdl.i(8))return {};
    auto result=std::make_shared<Studio>();
    const int nv=vvd.count(16,2000000),nf=vvd.count(48);
    QList<QMatrix4x4> pose;
    try{pose=initialPose(mdl,sequence);}catch(int){pose.clear();}
    auto &verts=result->verts;verts.reserve(nv);
    const qint64 vbase=vvd.i(56);
    vvd.at(vbase,48LL*nv);
    auto append=[&](int offset,int length){
        if(offset<0||length<0||offset+qint64(length)>nv||verts.size()+length>nv)throw 1;
        for(int j=0;j<length;j++){
            qint64 z=vbase+(offset+j)*48LL;
            V pos=vvd.vec3(z+16),normal=vvd.vec3(z+28);
            if(!pose.isEmpty()){
                V p,n;float total=0;
                int count=qMin(3,int(uchar(*vvd.at(z+15,1))));
                for(int k=0;k<count;k++){
                    int bone=uchar(*vvd.at(z+12+k,1));float weight=vvd.f(z+4*k);
                    if(bone>=pose.size()||weight<=0)continue;
                    const auto &m=pose.at(bone);p+=weight*(m*pos);n+=weight*m.mapVector(normal);total+=weight;
                }
                if(total>.01f){pos=p/total;normal=n.normalized();}
            }
            verts.append(StudioVertex{pos,normal,UV(vvd.f(z+40),vvd.f(z+44))});
        }
    };
    if(!nf)append(0,nv);
    for(int i=0;i<nf;i++){
        qint64 p=vvd.i(52)+12LL*i;
        append(vvd.i(p+4),vvd.i(p+8));
    }
    if(verts.size()!=nv)return {};
    QList<B> paths,mats;
    for(int k=0;k<mdl.count(212,256);k++){
        auto dir=mdl.name(mdl.i(mdl.i(216)+4LL*k));if(dir.size()&&!dir.endsWith('/'))dir+='/';paths.append(dir);
    }
    paths.append(B());
    for(int k=0;k<mdl.count(204,8192);k++){
        qint64 p=mdl.i(208)+64LL*k;auto tex=mdl.name(p+mdl.i(p));if(tex.endsWith(".vmt"))tex.chop(4);
        B mat=paths.first()+tex;
        for(auto &dir:std::as_const(paths))if(db.files.contains(dir+tex+".vmt")||db.files.contains(dir+tex+".vtf")){mat=dir+tex;break;}
        mats.append(mat);
    }
    int refs=mdl.count(220,65536),families=mdl.count(224,65536);
    if(skin<0||skin>=families)skin=0;
    const int bodies=mdl.count(232,2048);if(bodies!=vtx.i(28))return {};
    int triangles=0;
    for(int i=0;i<bodies;i++){
        qint64 part=mdl.i(236)+16LL*i,xpart=vtx.i(32)+8LL*i;
        int variants=mdl.count(part+4,4096);if(!variants)continue;
        int j=(qMax(0,body)/qMax(1,mdl.i(part+8)))%variants;
        qint64 model=part+mdl.i(part+12)+148LL*j,xmodel=xpart+vtx.i(xpart+4)+8LL*j;
        if(!vtx.i(xmodel))continue;
        qint64 lod=xmodel+vtx.i(xmodel+4);
        int meshCount=mdl.count(model+72,8192);if(meshCount!=vtx.i(lod))throw 1;
        for(int k=0;k<meshCount;k++){
            qint64 mm=model+mdl.i(model+76)+116LL*k,mx=lod+vtx.i(lod+4)+9LL*k;
            int slot=mdl.i(mm);if(families&&slot>=0&&slot<refs)slot=mdl.word(mdl.i(228)+2LL*(skin*qint64(refs)+slot));
            StudioPart section;section.mat=mats.value(slot,"__absent__");
            qint64 start=mdl.i(model+84)/48LL+mdl.i(mm+12);
            const int groups=vtx.count(mx,4096);
            for(int g=0;g<groups;g++){
                qint64 group=mx+vtx.i(mx+4)+g*25LL;
                int count=vtx.count(group,65536),n=vtx.count(group+8,4000000),strips=vtx.count(group+16,8192);
                auto map=vtx.at(group+vtx.i(group+4),9LL*count);
                auto indices=vtx.at(group+vtx.i(group+12),2LL*n);
                auto index=[&](int pos){
                    int local=u16(indices+2*pos);if(local>=count)throw 1;
                    qint64 ix=start+u16(map+9*local+4);if(ix<0||ix>=nv)throw 1;
                    return quint32(ix);
                };
                for(int si=0;si<strips;si++){
                    qint64 s=group+vtx.i(group+20)+si*27LL;
                    int len=vtx.count(s,n),begin=vtx.count(s+4,n);
                    if(begin+len>n)throw 1;
                    bool strip=(*vtx.at(s+18,1)&2)!=0;
                    for(int t=0;t+2<len;t+=strip?1:3){
                        auto a=index(begin+t),b=index(begin+t+1),c=index(begin+t+2);
                        if(a==b||b==c||a==c)continue;
                        if(strip&&(t&1))std::swap(a,b);
                        if(++triangles>4000000)throw 1;
                        for(auto idx:{a,b,c}){result->box.add(verts.at(idx).p);section.indices.append(idx);}
                    }
                }
            }
            if(!section.indices.isEmpty())result->parts.append(std::move(section));
        }
    }
    return result->box.valid()?result:StudioPtr();
}
inline StudioPtr Materials::studio(B name,int skin,int body,B sequence)const{
    if(!name.startsWith("models/")||!name.endsWith(".mdl"))return {};
    B key=name+'|'+B::number(skin)+'|'+B::number(body)+'|'+sequence;
    {QMutexLocker lock(&studioLock);auto it=cache.constFind(key);if(it!=cache.constEnd())return *it;}
    StudioPtr ptr;
    try{ptr=readStudio(*this,name,skin,body,sequence);}catch(int){ptr.reset();}
    QMutexLocker lock(&studioLock);cache.insert(key,ptr);return ptr;
}
static ResolveModel resolverFor(std::shared_ptr<Materials> db){
    return {[db](B name,int skin,int body,B sequence){return db->studio(name,skin,body,sequence);},db->editorModels};
}
