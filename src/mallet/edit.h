// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "example.h"
#include "construction.h"
#include "hollow.h"
#include "solidops.h"
enum Tool { Select,Wall,Entity,Light,Paint,Clip,Pan,Block,ToolCount };
enum class Handles { Size,Turn,Shear };
struct Edit{
    Scene scene;
    QSet<int> selected;
    int current=-1,face=-1,grid=16,depth=64,wallHeight=128,wallThickness=16;
    bool multiClick=false;
    Tool tool=Select;
    bool building()const{return tool==Wall||tool==Block;}
    BrushDraft draft;
    SurfaceStyle style;
    std::function<void(QPoint)> contextMenu=[](QPoint){};
    Handles handles=Handles::Size;
    V pivot;
    bool customPivot=false;
    V selectionPosition()const{
        if(active()&&selected.size()==1&&obj().point)return obj().position();
        return bounds().center();
    }
    V anchor()const{
        if(customPivot)return pivot;
        if(active()&&selected.size()==1&&obj().point)return vec(node().get("origin"));
        return bounds().center();
    }
    bool resizable()const{
        if(!active()||displacement())return false;
        for(int i:selected)if(!scene.objs.at(i).point)return true;
        return false;
    }
    void resetHandles(){handles=Handles::Size;customPivot=false;}
    void cycle(){
        if(!active()||tool!=Select||displacement())return;
        if(handles==Handles::Size)handles=Handles::Turn;
        else if(handles==Handles::Turn&&resizable())handles=Handles::Shear;
        else resetHandles();
        changed(false);
    }
    std::function<QImage(const Obj &)> icon;
    std::function<void()> redraw=[](){};
    bool previewing=false;
    QMatrix4x4 preview;
    B material="scp/map/concretefloor",classname="info_target";
    V cursor{};
    std::shared_ptr<Scene> pendingPrefab;
    Box prefabBounds;
    void dropPrefab(){
        if(!pendingPrefab)return;
        pendingPrefab.reset();changed(false);
    }
    void putPrefab(V at){
        auto source=std::move(pendingPrefab);
        if(!source)return;
        pointer(at);
        if(!insertPrefab(*source,at)){message("Не удалось вставить префаб");changed(false);}
    }
    template<class Draw> void prefabPreview(V at,Draw draw)const{
        V shift=at-prefabBounds.lo;
        for(const auto &o:std::as_const(pendingPrefab->objs))
            draw(Box{o.box.lo+shift,o.box.hi+shift});
    }
    bool showModels=true,showHelpers=true,showTools=false;
    B propModel;
    bool lit=true,markers=true,wire=false,cutaway=false;
    int serial=0,saved=0,version=0;
    struct State{Node doc;QSet<int> selected;int current,serial;};
    QList<State> undo,redo;
    QList<Node> clipboard;
    std::function<void(bool)> changed=[](bool){};
    std::function<void(QString)> message=[](QString){};
    std::function<void(V)> position=[](V){};
    State state()const{return {scene.doc,selected,current,serial};}
    void load(Scene s){
        scene=std::move(s);undo.clear();redo.clear();selected.clear();current=face=-1;
        serial=saved=0;cursor={};pendingPrefab.reset();resetHandles();previewing=false;draft={};style={};
    }
    bool dirty()const{return serial!=saved;}
    bool active()const{return current>=0&&current<scene.objs.size();}
    const Obj &obj()const{return scene.objs.at(current);}
    const Node &node()const{return obj().node(scene.doc);}
    bool editable(int i)const{return i>=0&&i<scene.objs.size()&&!scene.objs.at(i).layerHidden&&!scene.objs.at(i).locked;}
    #include "workshop.inl"
    void choose(int i,bool multi=false,int f=-1,bool individual=false){
        if(i>=0&&!editable(i)){message("Объект скрыт или заблокирован в VisGroups");return;}
        resetHandles();if(!multi)selected.clear();
        if(i>=0){
            bool remove=multi&&selected.contains(i);
            auto toggle=[&](int j){if(!editable(j))return;if(remove)selected.remove(j);else selected.insert(j);};
            B id=scene.objs.at(i).group;
            if(tool==Select&&!individual&&!id.isEmpty()){
                for(int j=0;j<scene.objs.size();++j)if(scene.objs.at(j).group==id)toggle(j);
            }else toggle(i);
        }
        current=selected.contains(i)?i:(selected.isEmpty()?-1:*selected.begin());face=current==i?f:-1;changed(false);
    }
    void context(QPoint global,int id,int f=-1){
        if(id>=0){
            if(!selected.contains(id))choose(id,false,f);
            else if(current!=id||face!=f){current=id;face=f;changed(false);}
        }
        contextMenu(global);
    }
    Box bounds(bool all=false)const{
        Box b;
        auto add=[&](const Obj &o){if(o.box.valid()){b.add(o.box.lo);b.add(o.box.hi);}};
        if(all){for(auto &o:scene.objs)add(o);}else for(int i:selected)add(scene.objs.at(i));
        if(!b.valid()){b.add(V(-128,-128,-32));b.add(V(128,128,128));}
        return b;
    }
    void commit(std::function<void()> op,bool added=false,bool deselect=false){
        State prev=state();Scene old=scene;undo.append(prev);if(undo.size()>60)undo.removeFirst();
        redo.clear();op();serial=++version;scene.index(&old);
        if(added||deselect){resetHandles();
            selected.clear();current=face=-1;
            if(added)for(int i=0;i<scene.objs.size();i++)if(scene.objs.at(i).id.toInt()>=old.nextId){selected.insert(i);current=i;}
        }
        trimSelection();changed(true);
    }
    void history(bool forward){
        auto &from=forward?redo:undo;auto &to=forward?undo:redo;
        if(from.isEmpty())return;to.append(state());auto st=from.takeLast();Scene old=scene;
        scene.doc=st.doc;scene.index(&old);selected=st.selected;current=st.current;
        selected.removeIf([&](int i){return i>=scene.objs.size();});
        if(current>=scene.objs.size())current=selected.isEmpty()?-1:*selected.begin();serial=st.serial;trimSelection();face=-1;resetHandles();changed(true);
    }
    void addBox(V a,V b){
        Box box;box.add(a);box.add(b);for(int i=0;i<3;i++)if(box.size()[i]<.01f)box.hi[i]+=grid;
        commit([&]{scene.insert(scene.block(box.lo,box.hi,material));},true);
    }
    void previewBrush(V p,V q,int normal,int sign=1,bool free=false){
        draft=BrushDraft::between(p,q,normal,sign,tool==Wall,wallThickness,wallHeight,depth);
        if(magnet&&!free&&tool==Wall&&draft.valid()&&(normal!=2||p.x()==q.x()||p.y()==q.y())){
            Box box;box.add(draft.corner(0));box.add(draft.corner(7));
            int k=normal==2?(p.x()==q.x()?1:0):1-normal;
            V along=axis(k)*(q[k]>p[k]?1:-1);
            auto a=alignWalls(box,{},-along,true,true),b=alignWalls(box,{},along,true,true);
            if((q[k]+b[k]-p[k]-a[k])*along[k]>=1)
                draft=BrushDraft::between(p+a,q+b,normal,sign,true,wallThickness,wallHeight,depth);
        }
        redraw();
    }
    void finishBrush(bool accept){
        auto shape=draft;draft={};redraw();
        if(!accept||!shape.valid())return;
        commit([&]{
            Node brush=scene.block({},shape.size,material);
            transform(brush,shape.pose);
            if(!style.normal.isNull()){
                QList<Face> faces;Box box;geometry(brush,-1,faces,box);
                for(const Face &f:faces)style.apply(brush.kids[f.side],f.normal);
            }
            scene.insert(brush);
        },true);
    }
    bool canHollow()const{
        return active()&&selected.size()==1&&obj().child>=0&&!obj().hidden&&!obj().disp&&obj().faces.size()>=4;
    }
    bool cutOpening(int along,float offset,float width,float sill,float height){
        if(!canHollow()||!SolidOps::rect(obj())||along<0||along>1)return false;
        auto box=obj().box;auto src=node();
        if(offset<1||width<1||sill<0||height<1||box.size()[along]-offset-width<1||box.size().z()-sill-height<1)return false;
        QList<Node> parts;
        auto piece=[&](float x,float right,float z,float top){
            Node n=src;
            for(auto &f:obj().faces){
                int k=qAbs(f.normal[along])>.99f?along:2;
                if(qAbs(f.normal[k])<.99f)continue;
                float at=box.lo[k]+(k==along?(f.normal[k]>0?right:x):(f.normal[k]>0?top:z));
                n.kids[f.side]=Hollow::offset(src.kids.at(f.side),axis(k)*(at-f.d/f.normal[k]));
            }
            if(!Hollow::clean(n))return false;
            parts.append(n);return true;
        };
        float end=offset+width,h=box.size().z();
        if(!piece(0,offset,0,h)||!piece(end,box.size()[along],0,h)||!piece(offset,end,sill+height,h)||
           (sill>0&&!piece(offset,end,0,sill)))return false;
        commit([&]{scene.remove(selected);for(auto &n:parts){scene.renumber(n);scene.insert(n);}},true);
        return true;
    }
    void applyShape(Node n){
        if(!canHollow()||n.kind!="solid")return;
        commit([&]{
            for(auto &s:n.kids)if(s.kind=="side"&&s.get("id").isEmpty())s.set("id",scene.uid());
            obj().node(scene.doc)=n;face=-1;resetHandles();
        });
    }
    bool makeHollow(int thickness){
        if(!canHollow()){message("Выбери один обычный браш мира без displacement");return false;}
        if(!thickness){message("Толщина стенки не может быть нулевой");return false;}
        auto parts=Hollow::walls(node(),obj().faces,thickness);
        if(parts.isEmpty()){message("Не удалось создать полость. Проверь форму браша или уменьши толщину.");return false;}
        commit([&]{
            scene.remove(selected);
            for(Node &part:parts){scene.renumber(part);scene.insert(part);}
        },true);
        message(QString("Make Hollow   ·   стенок %1   ·   толщина %2").arg(parts.size()).arg(qAbs(thickness)));
        return true;
    }
    void addEnt(V p){
        commit([&]{auto n=scene.entity(tool==Light?B("light_dynamic"):classname,p);
            if(tool==Entity&&classname.startsWith("prop_")&&!propModel.isEmpty())n.set("model",propModel);
            scene.insert(n);},true);
    }
    void erase(){if(active())commit([&]{scene.remove(selected);},false,true);}
    bool displacement()const{for(int i:selected)if(scene.objs.at(i).disp)return true;return false;}
    void matrix(const QMatrix4x4 &m,float angle=0){
        if(!active())return;
        if(customPivot)pivot=m*pivot;
        commit([&]{for(int i:std::as_const(selected))transform(scene.objs.at(i).node(scene.doc),m,angle);});
    }
    void move(V d,bool clone=false){
        if(!active()||d.isNull())return;
        QMatrix4x4 m;m.translate(d);if(!clone){matrix(m);return;}
        QList<Node> copies;
        for(int i:std::as_const(selected))copies.append(scene.objs.at(i).node(std::as_const(scene.doc)));
        commit([&]{
            for(auto &n:copies){
                scene.renumber(n);transform(n,m);
                if(n.index("editor")>=0)n.child("editor").drop("groupid");
                scene.insert(n);
            }
        },true);
    }
    void resize(Box to){
        if(!active()||displacement()){message("Масштабирование displacement отключено");return;}
        Box from=bounds();V s=to.size()/from.size();
        if(s.x()<=0||s.y()<=0||s.z()<=0)return;
        QMatrix4x4 m;m.translate(to.lo);m.scale(s);m.translate(-from.lo);matrix(m);
    }
    void rotate(float angle){
        if(!active()||displacement())return;
        V p=anchor();QMatrix4x4 m;m.translate(p);m.rotate(angle,0,0,1);m.translate(-p);matrix(m,angle);
    }
    void copy(){clipboard.clear();for(int i:std::as_const(selected))clipboard.append(scene.objs.at(i).node(std::as_const(scene.doc)));}
    void paste(){pasteSeries(1,V(grid,grid,0),0);}
    void pasteSeries(int count,V step,float angle){
        if(clipboard.isEmpty()||count<1)return;
        Box box;
        if(angle){
            for(auto &node:std::as_const(clipboard)){
                Obj o;o.build(node,{});
                if(o.disp){message("Вращение displacement отключено");return;}
                if(o.box.valid()){box.add(o.box.lo);box.add(o.box.hi);}
            }
            if(!box.valid())return;
        }
        commit([&]{
            for(int k=1;k<=count;k++){
                QMatrix4x4 m;m.translate(step*k);
                if(angle){m.translate(box.center());m.rotate(angle*k,0,0,1);m.translate(-box.center());}
                for(Node n:std::as_const(clipboard)){
                    scene.renumber(n);transform(n,m,angle*k);
                    if(n.index("editor")>=0)n.child("editor").drop("groupid");
                    scene.insert(n);
                }
            }
        },true);
    }
    void property(B key,B val,bool drop=false){
        if(!active()||key.isEmpty()||key=="id"||key.contains('"')||val.contains('"')||key.contains('\n')||val.contains('\n'))return;
        commit([&]{auto &n=obj().node(scene.doc);if(drop)n.drop(key);else n.set(key,val);});
    }
    void sample(int i,int j){
        if(i<0||j<0)return;
        const auto &o=scene.objs.at(i);
        const auto &side=o.side(std::as_const(scene.doc),j);
        material=side.get("material");style.read(side,o.faces.at(j).normal);
        choose(i,false,j,true);
        message("Образец   ·   "+display(material)+"   ·   ПКМ применить к грани");
    }
    void paint(int i,int j,bool whole){
        if(i<0||j<0)return;
        choose(i,false,j,true);texture(material,!whole);
    }
    void texture(B mat,bool single=false){
        if(!active()||mat.isEmpty()||mat.contains('"'))return;
        struct Change{int i,j;Node side;};
        QList<Change> changes;
        for(int i:std::as_const(selected)){
            const auto &o=scene.objs.at(i);
            for(int j=0;j<o.faces.size();++j){
                if(single&&(i!=current||j!=face))continue;
                const auto &before=o.side(std::as_const(scene.doc),j);
                Node after=before;after.set("material",mat);
                if(mat==material)style.apply(after,o.faces.at(j).normal);
                if(after.kv!=before.kv)
                    changes.append({i,j,after});
            }
        }
        if(!changes.isEmpty())commit([&]{
            for(const auto &change:changes)scene.objs.at(change.i).side(scene.doc,change.j)=change.side;
        });
    }
    QSet<B> selectedGroups()const{
        QSet<B> ids;
        for(int i:selected){const auto &g=scene.objs.at(i).group;if(!g.isEmpty())ids.insert(g);}
        return ids;
    }
    bool canGroup()const{
        if(selected.size()<2)return false;
        const auto &id=scene.objs.at(*selected.begin()).group;
        if(id.isEmpty())return true;
        for(int i:selected)if(scene.objs.at(i).group!=id)return true;
        return false;
    }
    // Include hidden members when clearing a VMF group, even when Ctrl+H is off.
    void removeGroups(QSet<B> ids,bool detach){
        if(ids.isEmpty())return;
        auto visit=[&](auto &self,Node &parent)->void{
            for(int i=0;i<parent.kids.size();++i){
                const Node &n=parent.kids.at(i);
                if(n.kind=="world"||n.kind=="hidden"){self(self,parent.kids[i]);continue;}
                B id=n.find("editor").get("groupid");
                if(!ids.contains(id))continue;
                if(detach)parent.kids[i].child("editor").drop("groupid");
                else ids.remove(id);
            }
        };
        visit(visit,scene.doc);
        scene.doc.child("world").kids.removeIf([&](const Node &k){return k.kind=="group"&&ids.contains(k.get("id"));});
    }
    void group(){
        if(selected.size()<2){message("Для группы выбери несколько объектов с Ctrl");return;}
        if(!canGroup()){message("Объекты уже в одной группе");return;}
        auto old=selectedGroups();
        commit([&]{
            B id=scene.uid();Node g{"group",{{"id",id}}};
            g.child("editor").set("color","205 205 205");
            scene.doc.child("world").kids.append(g);
            for(int i:std::as_const(selected))scene.objs.at(i).node(scene.doc).child("editor").set("groupid",id);
            removeGroups(old,false);
        });
    }
    void selectGroup(){
        if(!active())return;B id=obj().group;
        if(id.isEmpty()){message("Объект вне группы");return;}
        resetHandles();selected.clear();for(int i=0;i<scene.objs.size();++i)if(editable(i)&&scene.objs.at(i).group==id)selected.insert(i);
        face=-1;changed(false);
    }
    void ungroup(){
        auto ids=selectedGroups();if(ids.isEmpty()){message("В выделении нет групп");return;}
        for(int i=0;i<scene.objs.size();i++)if(!editable(i)&&ids.contains(scene.objs.at(i).group)){message("Сначала разблокируй всю группу");return;}
        commit([&]{
            for(int i=0;i<scene.objs.size();++i)if(ids.contains(scene.objs.at(i).group))selected.insert(i);
            removeGroups(ids,true);resetHandles();
        });
    }
    void tie(B cls){
        if(!active())return;
        for(int i:selected)if(scene.objs.at(i).child<0||scene.objs.at(i).hidden){message("Выбери только браши мира");return;}
        commit([&]{
            Node ent=scene.entity(cls,{});ent.drop("origin");ent.drop("angles");
            for(int i:std::as_const(selected))ent.kids.append(scene.objs.at(i).node(std::as_const(scene.doc)));
            scene.remove(selected);scene.insert(ent);
        },true);
    }
    void untie(){
        if(!active()||obj().child>=0||obj().point||obj().hidden)return;
        commit([&]{Node n=node();scene.remove({current});for(Node child:std::as_const(n.kids))if(child.kind=="solid"){scene.renumber(child);scene.insert(child);}},true);
    }
    void split(V a,V b,int normal){
        if(!active()||obj().child<0||obj().hidden||obj().disp||a==b){message("Для разреза выбери обычный браш");return;}
        V c=a+axis(normal)*64,dir=cross(c-a,b-a).normalized();bool left=false,right=false;
        for(auto &f:obj().faces)for(V p:f.poly){float d=dot(dir,p-a);left|=d<-.1;right|=d>.1;}
        if(!left||!right){message("Линия не пересекает браш");return;}
        commit([&]{
            Node s=node();scene.remove({current});
            for(int pass=0;pass<2;pass++){
                Node part=s;part.kids.append(scene.makeSide(a,pass?c:b,pass?b:c,material));
                QList<Face> fs;Box box;geometry(part,-1,fs,box);
                QSet<int> valid;for(auto &f:fs)valid.insert(f.side);
                for(int j=part.kids.size()-1;j>=0;j--)if(part.kids.at(j).kind=="side"&&!valid.contains(j))part.kids.removeAt(j);
                scene.renumber(part);scene.insert(part);
            }
        },true);
    }
    V pointer(V p){cursor=p;position(p);return p;}
};

// One transaction per gesture. Until release, the document and its spatial index stay intact.
struct SelectionDrag{
    enum Operation { None,Translate,Stretch,Turn,Shear,Pivot };
    Operation op=None;
    bool moving=false,again=false,clone=false;
    Box box;
    V sides,delta,center;
    int shearAxis=-1;
    float angle=0;
    QString caption;
    void begin(Edit &e,Operation kind,bool repeat=false,bool duplicate=false,V grip={},int along=-1){
        *this=SelectionDrag();op=kind;again=repeat;clone=duplicate;sides=grip;shearAxis=along;
        box=e.bounds();center=e.anchor();e.preview.setToIdentity();
    }
    void update(Edit &e,V d,bool free,float degrees=0,V normal=V(0,0,1)){
        moving=true;QMatrix4x4 m;
        auto fit=[&](float x){return free?x:snapped(x,e.grid);};
        switch(op){
        case Translate:
            delta=free?d:e.alignWalls(box,snap(d,e.grid),d);m.translate(delta);
            caption=(clone?"Копия   ":"Сдвиг   ")+display(str(delta));break;
        case Pivot:
            delta=d;
            for(int k=0;k<3;k++)if(normal[k]==0)delta[k]=fit(center[k]+d[k])-center[k];
            caption="Центр   "+display(str(center+delta));break;
        case Stretch:{
            Box to=box;
            for(int k=0;k<3;k++){
                if(sides[k]<0)to.lo[k]=qMin(box.hi[k]-1.f,fit(box.lo[k]+d[k]));
                if(sides[k]>0)to.hi[k]=qMax(box.lo[k]+1.f,fit(box.hi[k]+d[k]));
            }
            if(!free&&e.magnet){
                V changes;for(int k=0;k<3;k++)changes[k]=sides[k]>0?to.hi[k]-box.hi[k]:to.lo[k]-box.lo[k];
                changes=e.alignWalls(box,changes,sides,true);
                for(int k=0;k<3;k++){
                    if(sides[k]>0)to.hi[k]=qMax(box.lo[k]+1,box.hi[k]+changes[k]);
                    if(sides[k]<0)to.lo[k]=qMin(box.hi[k]-1,box.lo[k]+changes[k]);
                }
            }
            if(to.lo!=box.lo||to.hi!=box.hi){
                V ratio(1,1,1);
                for(int k=0;k<3;k++)if(box.size()[k]>.0001f)ratio[k]=to.size()[k]/box.size()[k];
                m.translate(to.lo);m.scale(ratio);m.translate(-box.lo);
            }
            caption=display(str(to.size())).replace(" "," × ");break;
        }
        case Turn:
            angle=free?degrees:snapped(degrees,15);
            if(qAbs(angle)>.0001f){m.translate(center);m.rotate(angle,normal);m.translate(-center);}
            caption=QString::number(angle,'f',free?1:0)+"°";break;
        case Shear:
            for(int k=0;k<3;k++)if(sides[k]&&box.size()[k]>.0001f){
                float shift=fit(d[shearAxis]),fixed=sides[k]>0?box.lo[k]:box.hi[k];
                if(shift){m(shearAxis,k)=shift*sides[k]/box.size()[k];m(shearAxis,3)=-fixed*float(m(shearAxis,k));}
                caption="Наклон   "+display(fmt(shift));break;
            }break;
        default:return;
        }
        e.preview=m;e.previewing=true;e.redraw();
    }
    bool cancel(Edit &e){
        if(op==None)return false;
        op=None;e.previewing=false;e.preview.setToIdentity();e.redraw();return true;
    }
    void finish(Edit &e){
        auto kind=op;auto m=e.preview;
        if(!cancel(e)||!e.active())return;
        if(!moving){if(again)e.cycle();return;}
        if(kind==Pivot){e.pivot=center+delta;e.customPivot=true;e.redraw();}
        else if(kind==Translate)e.move(delta,clone);
        else if(!m.isIdentity())e.matrix(m,angle);
    }
};
