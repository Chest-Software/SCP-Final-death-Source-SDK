// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "model.h"
static Scene emptyScene(){
    Scene s; s.doc.kids={
        Node{"versioninfo",{{"editorversion","400"},{"editorbuild","10912"},{"mapversion","1"},{"formatversion","100"},{"prefab","0"}}},
        Node{"visgroups"},Node{"viewsettings",{{"bSnapToGrid","1"},{"bShowGrid","1"},{"nGridSpacing","16"}}},
        Node{"world",{{"id",s.uid()},{"mapversion","1"},{"classname","worldspawn"},{"skyname","sky_day01_01"},{"detailmaterial","detail/detailsprites"},{"detailvbsp","detail.vbsp"}}},
        Node{"cameras",{{"activecamera","-1"}}},Node{"cordons",{{"active","0"}}}};
    return s;
}
static Scene demo(){
    Scene s=emptyScene();
    auto add=[&](V a,V b,B m,float scale=.125f){
        s.insert(s.block(a,b,"scp/map/"+m,scale));
    };
    auto tile=[&](V a,V b,B m){
        auto n=s.block(a,b,"scp/map/"+m);float w=b.y()-a.y(),h=b.z()-a.z();
        for(auto &f:n.kids){
            f.set("uaxis","[0 -1 0 "+fmt(2048*b.y()/w)+"] "+fmt(w/2048));
            f.set("vaxis","[0 0 -1 "+fmt(2048*b.z()/h)+"] "+fmt(h/2048));
        }s.insert(n);
    };
    add({-384,-256,-16},{384,256,0},"concretefloor",.0625f);
    add({-384,-256,224},{384,256,240},"ceiling",.0625f);
    for(int sign:{-1,1}){
        int y=sign==1?256:-272,x=sign==1?384:-400;
        add({-400,float(y),-16},{400,float(y+16),240},"whitewall");
        add({float(x),-256,-16},{float(x+16),240+16,240},"whitewall");
        auto strip=[&](int x0,int x1,int depth,int low,int high,B m){
            float edge=sign*256,inner=edge-sign*depth;
            add({float(x0),qMin(edge,inner),float(low)},{float(x1),qMax(edge,inner),float(high)},m,.0625f);
        };
        strip(-384,384,4,0,40,"metalpanels");strip(-384,384,6,40,46,"red");
        strip(-384,384,4,172,224,"metal3");
        for(int i=-320;i<=320;i+=160){
            strip(i-8,i+8,14,0,208,"metal3");strip(i-14,i+14,20,0,34,"metal");
            strip(i-14,i+14,20,164,208,"metal");
        }
        for(int i=-240;i<380;i+=160){
            int yy=sign*116;
            add({float(i-52),float(yy-11),211},{float(i+52),float(yy+11),224},"metal3");
            add({float(i-48),float(yy-7),208},{float(i+48),float(yy+7),211},"white");
        }
    }
    for(int i=-320;i<=320;i+=160)add({float(i-8),-256,207},{float(i+8),256,224},"metal3");
    add({352,-112,0},{384,112,176},"metalpanels",.08f);
    add({336,-92,0},{352,92,152},"metal3");
    tile({333,-72,0},{336,72,136},"door");
    add({328,-7,0},{333,7,136},"metal3");
    add({331,-64,141},{336,64,146},"red");
    tile({378,124,70},{384,228,174},"scplogo");
    tile({378,-212,72},{384,-140,144},"label173");
    for(V v:{V(92,-190,0),V(12,-174,0),V(76,-180,68),V(180,156,0)}){
        add(v,v+V(68,68,68),"metalpanels",.036f);
        for(float z:{3.f,57.f})add(v+V(-1,-1,z),v+V(69,69,z+7),"metal3",.05f);
        for(float y:{6.f,55.f})add(v+V(-2,y,0),v+V(70,y+7,68),"metal",.04f);
    }
    auto ent=[&](B cls,V v,B name={}) -> Node&{
        Node n=s.entity(cls,v);if(name.size())n.set("targetname",name);
        s.insert(n);return s.doc.kids.last();
    };
    ent("info_player_start",{-292,0,8});ent("info_player_deathmatch",{-260,42,8});
    ent("info_target",{235,48,8},"entry");
    ent("info_target",{-84,64,8},"exit");
    auto &task=ent("aiscripted_schedule",{240,96,16},"patrol");
    task.set("m_iszEntity","mallet_actor");task.set("goalent","exit");task.set("schedule","1");
    task.set("interruptability","2");task.set("spawnflags","4");task.set("m_flRadius","0");
    for(int i=-240;i<=240;i+=160)for(int j:{-116,116}){
        auto &n=ent("light",{float(i),float(j),188});
        n.set("_light",j<0?"164 204 255 110":"255 238 203 115");n.set("_zero_percent_distance","310");
    }
    auto &alarm=ent("light_dynamic",{284,0,138},"alarm");
    alarm.set("_light","255 54 25");alarm.set("brightness","4");alarm.set("distance","182");
    auto &fill=ent("light_dynamic",{22,-66,129},"fill");
    fill.set("_light","86 186 255");fill.set("brightness","3");fill.set("distance","238");
    s.index();return s;
}
