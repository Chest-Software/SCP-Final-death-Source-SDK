// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
    bool magnet=true;
    V alignWalls(Box box,V delta,V axes,bool stretch=false,bool creating=false)const{
        if(!magnet||(!creating&&(!canHollow()||!SolidOps::rect(obj()))))return delta;
        V result=delta,best(4.001f,4.001f,4.001f);
        for(int i=0;i<scene.objs.size();i++){
            const auto &o=scene.objs.at(i);if((!creating&&i==current)||o.layerHidden||!SolidOps::rect(o))continue;
            for(int k=0;k<3;k++){
                if(!axes[k])continue;
                bool near=true;
                for(int j=0;j<3;j++)if(j!=k){
                    float a=box.lo[j]+(!stretch||axes[j]<0?delta[j]:0);
                    float b=box.hi[j]+(!stretch||axes[j]>0?delta[j]:0);
                    if(a>=o.box.hi[j]||b<=o.box.lo[j])near=false;
                }
                if(!near)continue;
                for(int sign:{-1,1}){
                    if(stretch&&axes[k]*sign<=0)continue;
                    float target=sign>0?o.box.lo[k]-box.hi[k]:o.box.hi[k]-box.lo[k];
                    float diff=qAbs(target-delta[k]);
                    if(diff<best[k]){best[k]=diff;result[k]=target;}
                }
            }
        }
        return result;
    }
    bool stairs(V base,int steps,int width,int run,int rise,int direction){
        if(steps<1||steps>256||width<1||run<1||rise<1||direction<0||direction>3)return false;
        V step=axis(direction%2)*(direction<2?run:-run),across=axis(1-direction%2)*width;
        Box bounds;bounds.add(base);bounds.add(base+step*steps+across+axis(2)*(steps*rise));
        for(int j=0;j<3;j++)if(bounds.lo[j]<-16384||bounds.hi[j]>16384)return false;
        commit([&]{
            Node group{"group",{{"id",scene.uid()}}};scene.doc.child("world").kids.append(group);
            for(int i=0;i<steps;i++){
                Box b;b.add(base+step*i);b.add(base+step*(i+1)+across+axis(2)*((i+1)*rise));
                Node solid=scene.block(b.lo,b.hi,material);
                solid.child("editor").set("groupid",group.get("id"));scene.insert(solid);
            }
        },true);
        return true;
    }
    B prefabData()const{
        auto out=emptyScene();
        for(int i:selected){
            Node n=scene.objs.at(i).node(scene.doc);
            if(n.index("editor")>=0){auto &ed=n.child("editor");ed.drop("groupid");ed.drop("visgroupid");}
            out.renumber(n);out.insert(n);
        }
        return out.doc.data();
    }
    bool insertPrefab(const Scene &src,V at){
        if(!src.error.isEmpty()||src.objs.isEmpty())return false;
        Box bounds;QSet<B> used;QMap<B,B> remap;
        for(auto &o:scene.objs)used.insert(o.name.toLower());
        for(auto &o:src.objs){
            if(!o.box.valid())return false;
            bounds.add(o.box.lo);bounds.add(o.box.hi);
            if(o.name.isEmpty()||remap.contains(o.name.toLower()))continue;
            B name=o.name;int suffix=1;
            while(used.contains(name.toLower()))name=o.name+"_"+B::number(++suffix);
            used.insert(name.toLower());remap.insert(o.name.toLower(),name);
        }
        QMatrix4x4 move;move.translate(at-bounds.lo);
        commit([&]{
            for(auto &o:src.objs){
                Node n=o.node(src.doc);scene.renumber(n);transform(n,move);
                if(n.index("editor")>=0){n.child("editor").drop("groupid");n.child("editor").drop("visgroupid");}
                for(auto &p:n.kv)if(p.key=="targetname"||p.key=="target"||p.key=="parentname")
                    p.val=remap.value(p.val.toLower(),p.val);
                if(n.index("connections")>=0)for(auto &p:n.child("connections").kv){
                    int pos=p.val.indexOf(p.val.contains(char(27))?char(27):',');
                    if(pos>0){B key=p.val.left(pos);p.val=remap.value(key.toLower(),key)+p.val.mid(pos);}
                }
                scene.insert(n);
            }
        },true);return true;
    }
    bool connectEntities(int from,int to,B event,B input,B parameter,float delay,bool once){
        if(from<0||to<0||from>=scene.objs.size()||to>=scene.objs.size())return false;
        for(int i:{from,to})if(!editable(i)||scene.objs.at(i).child>=0)return false;
        auto invalid=[](B v){return v.contains('"')||v.contains('\n')||v.contains('\r')||v.contains(char(27))||v.contains(',');};
        if(event.isEmpty()||input.isEmpty()||invalid(event)||invalid(input)||invalid(parameter))return false;
        B name=scene.objs.at(to).name;
        if(invalid(name))return false;
        if(name.isEmpty()){
            QSet<B> names;for(auto &o:scene.objs)names.insert(o.name.toLower());
            name="mallet_"+scene.objs.at(to).id;
            while(names.contains(name.toLower()))name+="_";
        }
        commit([&]{
            scene.objs.at(to).node(scene.doc).set("targetname",name);
            auto &out=scene.objs.at(from).node(scene.doc).child("connections");
            out.kv.append(Pair{event,name+","+input+","+parameter+","+fmt(delay)+(once?",1":",-1")});
        });return true;
    }
    void assignLayer(B id,bool add){
        if(!active())return;
        commit([&]{for(int i:std::as_const(selected)){
            auto &ed=scene.objs.at(i).node(scene.doc).child("editor");
            ed.kv.removeIf([&](const Pair &p){return p.key=="visgroupid"&&p.val==id;});
            if(add)ed.kv.append(Pair{"visgroupid",id});
        }});
    }
    void trimSelection(){
        selected.removeIf([&](int i){return !editable(i);});
        if(!selected.contains(current)){current=selected.isEmpty()?-1:*selected.begin();face=-1;}
    }
