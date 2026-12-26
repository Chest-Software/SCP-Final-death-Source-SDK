// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "materials.h"
// The legacy x86 tools don't recognize SCP's PBR shader. Feed them lightmapped
// materials through a temporary mount. VMF, VTF, material names and live PBR files stay intact.
static int mountForBake(const Materials &db,const QString &stage,const Scene &scene){
    QString root=QFileInfo(db.game).absolutePath();
    auto info=QString(R"cfg("GameInfo"
{
 game "Mallet"
 GameData "%1/bin/hl2mp.fgd"
 FileSystem
 {
  SteamAppId 243750
  SearchPaths
  {
   game+mod+mod_write+default_write_path |gameinfo_path|.
   game+mod "%2"
   game "%2/hl2_pak.vpk"
   game "%2/hl2_textures.vpk"
   game "%2/hl2_misc.vpk"
   platform "%1/platform/platform_misc.vpk"
  }
 }
}
)cfg").arg(root,db.game);
    if(!saveFile(stage+"/gameinfo.txt",info.toLocal8Bit()))return -1;
    QSet<B> mats;for(auto &o:scene.objs)for(auto &f:o.faces)mats.insert(f.mat);
    int count=0;
    for(B mat:mats){
        if(mat.contains("..")||mat.contains(':')||mat.contains('\\')||mat.startsWith('/'))continue;
        auto src=db.files.value(mat+".vmt");if(src.file.isEmpty())continue;
        auto raw=src.read(1024*1024);auto lower=raw.toLower();
        int i=lower.indexOf("pbr"),brace=lower.indexOf('{');
        if(i<0||brace<i||lower.mid(i+3,brace-i-3).trimmed().replace("\"","").trimmed().size())continue;
        raw.replace(i,3,"LightmappedGeneric");
        QString path=stage+"/materials/"+QString::fromUtf8(mat)+".vmt";
        if(!QDir().mkpath(QFileInfo(path).absolutePath())||!saveFile(path,raw))return -1;
        count++;
    }
    return count;
}
static int lumpSize(const B &data,int n){
    if(data.size()<1036||!data.startsWith("VBSP"))return -1;
    auto p=data.constData()+8+n*16;
    qint64 len=u32(p+4),start=u32(p);
    return start+len<=data.size()?int(len):-1;
}

// VBSP counts prop_static in the 8192-entry input array even though they
// are stored in the separate game lump. Rebuild that lump with -onlyprops.
struct BakePasses{
    B props;
    int total=0,statics=0;
    static void simplify(Node &solid,bool terrain){
        for(Node &face:solid.kids){
            if(face.kind!="side"||face.index("dispinfo")>=0)continue;
            if(!terrain&&face.get("material").compare("tools/toolsnodraw",Qt::CaseInsensitive)!=0)continue;
            auto a=numbers(face.get("plane"));int k=0;
            while(k<3&&(a[k]!=a[k+3]||a[k]!=a[k+6]))++k;
            if(!terrain&&k==3)continue;
            // Only the displacement face contributes to detail placement in pass two.
            if(terrain)face.set("material","tools/toolsnodraw");
            face.set("uaxis",k==0?"[0 1 0 0] 0.25":"[1 0 0 0] 0.25");
            face.set("vaxis",k==2?"[0 -1 0 0] 0.25":"[0 0 -1 0] 0.25");
            face.set("rotation","0");face.set("lightmapscale","16");
        }
    }
    QString prepare(const Node &doc,const QString &tempVmf,bool force=false,int limit=8192){
        *this={};
        for(const auto &n:doc.kids)if(n.kind=="entity")++total;
        if(!force&&total<limit-1)return {};
        Node main,models;
        int extra=0;
        for(const Node &n:doc.kids){
            if(n.kind=="world"){
                Node world=n,terrain=n;terrain.kids.clear();
                for(Node &brush:world.kids)if(brush.kind=="solid"){
                    bool disp=false;
                    for(const auto &side:std::as_const(brush.kids))if(side.index("dispinfo")>=0)disp=true;
                    if(disp){Node base=brush;simplify(base,true);terrain.kids.append(base);}
                    simplify(brush,false);
                }
                main.kids.append(world);models.kids.append(terrain);continue;
            }
            if(n.kind!="entity"){main.kids.append(n);continue;}
            B cls=n.get("classname").toLower();
            bool prop=cls=="prop_static"||cls=="static_prop";
            if(prop)++statics;else{
                Node ent=n;
                if(ent.index("solid")>=0)for(Node &brush:ent.kids)if(brush.kind=="solid")simplify(brush,false);
                main.kids.append(ent);
            }
            if(prop||cls=="info_lighting"||cls=="prop_detail"||cls=="detail_prop"||
               cls=="prop_detail_sprite"){
                models.kids.append(n);if(!prop)++extra;
            }
        }
        if(!statics&&total<limit-1)return {};
        if(!statics||total-statics>=limit-1||statics+extra>=limit-1)
            return QString("Лимит VBSP %3. Основной проход %1, модели %2. Уменьши число сущностей.").arg(total-statics+1).arg(statics+extra+1).arg(limit);
        if(!saveFile(tempVmf,main.data()))return "Не удалось создать временную VMF для первого прохода";
        props=models.data();return {};
    }
};
