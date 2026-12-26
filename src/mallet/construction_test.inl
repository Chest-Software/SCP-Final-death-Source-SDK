// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
// Exercise editing through the real Qt viewports. No writes outside the test folder.
{
    auto &e=w.e;
    check(w.db->files.value("mallet/bridge.lua").read(65536).contains("__MAP__"),"Lua template loads from Mallet VPK");
    {
        auto test=emptyScene();
        test.insert(test.entity("prop_static",{20,10,10}));
        test.insert(test.entity("info_lighting",{}));
        test.insert(test.entity("light",{}));
        auto old=test.doc.data();BakePasses p;QString file=dir.absoluteFilePath("split.vmf");
        auto result=p.prepare(test.doc,file,true);B main=readFile(file);
        check(result.isEmpty()&&main.contains("\"light\"")&&!main.contains("prop_static")&&p.props.contains("prop_static")&&
              p.props.contains("info_lighting")&&!p.props.contains("\"light\"")&&test.doc.data()==old,"Static prop compiler pass preserves source and lighting origins");
    }
    auto clear=[&]{
        w.setTool(Select);e.load(emptyScene());e.scene.index();e.material="scp/map/concretefloor";
        w.refresh(true);for(auto v:w.orth)v->frame(true);
    };
    auto mouse=[](QWidget *view,QEvent::Type type,QPointF pt,Qt::MouseButton key,Qt::KeyboardModifiers mods=Qt::NoModifier){
        QMouseEvent ev(type,pt,view->mapToGlobal(pt),type==QEvent::MouseMove?Qt::NoButton:key,
                       type==QEvent::MouseButtonRelease?Qt::NoButton:key,mods);
        QApplication::sendEvent(view,&ev);
    };
    auto stroke=[&](QWidget *v,QPointF p,QPointF q,Qt::MouseButton key=Qt::LeftButton,Qt::KeyboardModifiers mods=Qt::NoModifier){
        mouse(v,QEvent::MouseButtonPress,p,key,mods);
        mouse(v,QEvent::MouseMove,q,key,mods);
        mouse(v,QEvent::MouseButtonRelease,q,key,mods);
    };
    auto right=[&](QWidget *v,QPointF p){stroke(v,p,p,Qt::RightButton);};
    auto left=[&](QWidget *v,QPointF p){stroke(v,p,p);};
    auto top=w.orth[0];auto view=w.world;
    w.page(0);pause(50);clear();
    w.tools[Wall]->click();w.wallThickness->setValue(12);w.wallHeight->setValue(112);
    auto a=top->mapPoint({-64,0,0}),b=top->mapPoint({64,0,0});
    auto empty=e.scene.doc.data();
    left(top,a);
    check(e.tool==Wall&&e.scene.doc.data()==empty&&e.undo.isEmpty(),"Wall click never inserts a cube");
    mouse(top,QEvent::MouseButtonPress,a,Qt::LeftButton);mouse(top,QEvent::MouseMove,b,Qt::LeftButton);
    check(e.draft.valid()&&e.draft.size==V(128,12,112)&&e.scene.doc.data()==empty,"XY wall preview uses thickness and height");
    w.grab().save(dir.filePath("wall_xy.png"));
    w.cancelGesture();mouse(top,QEvent::MouseButtonRelease,b,Qt::LeftButton);
    check(!e.draft.valid()&&e.scene.doc.data()==empty&&e.undo.isEmpty(),"Cancel XY wall");
    stroke(top,a,b);
    check(e.active()&&e.bounds().size()==V(128,12,112)&&e.obj().faces.size()==6&&e.undo.size()==1,"XY wall commit");
    e.history(false);
    stroke(top,a,top->mapPoint({0,64,0}));
    check(e.active()&&e.obj().faces.size()==6&&qAbs(e.bounds().size().x()-72.4853)<.03,"Diagonal XY wall is a rotated prism");
    e.history(false);
    for(int k:{1,2}){
        auto v=w.orth[k];V end=axis(k-1)*80+axis(2)*64;
        stroke(v,v->mapPoint({}),v->mapPoint(end));
        check(e.active()&&e.bounds().size()==end+axis(2-k)*12,"Elevation wall "+QString::number(k));
        e.history(false);
    }
    w.wallHeight->setValue(128);w.wallThickness->setValue(16);
    w.tools[Block]->click();
    stroke(top,top->mapPoint({-64,-48,0}),top->mapPoint({64,48,0}));
    check(e.active()&&e.bounds().size()==V(128,96,64),"Rectangular brush remains available");
    auto boxBytes=e.scene.doc.data();
    {
        std::unique_ptr<QMenu> menu(w.objectMenu());
        auto first=menu->actions().first();
        check(first->isEnabled()&&first->text().startsWith("Make Hollow"),"Context menu offers Make Hollow on a single solid");
    }
    check(!e.makeHollow(0)&&!e.makeHollow(32)&&!e.makeHollow(50)&&boxBytes==e.scene.doc.data()&&e.undo.size()==1,
          "Reject zero and collapsed cavities without an edit");
    auto volume=[&]{
        double result=0;
        for(const auto &o:std::as_const(e.scene.objs))for(const auto &f:o.faces)
            for(int i=2;i<f.poly.size();i++)result+=dot(f.poly[0],cross(f.poly[i-1],f.poly[i]))/6.;
        return result;
    };
    auto validShell=[&]{
        if(e.selected.size()!=6||e.scene.objs.size()!=6)return false;
        QSet<B> ids;
        for(auto &o:std::as_const(e.scene.objs)){
            if(o.faces.size()!=6)return false;
            ids.insert(o.id);for(int j=0;j<6;j++)ids.insert(o.side(std::as_const(e.scene.doc),j).get("id"));
        }
        return ids.size()==42;
    };
    check(e.makeHollow(8)&&validShell()&&e.bounds().size()==V(128,96,64)&&qAbs(volume()-(128*96*64-112*80*48))<1,
          "Inward hollow creates six non-overlapping walls and unique IDs");
    auto hollowBytes=e.scene.doc.data();
    {
        std::unique_ptr<QMenu> menu(w.objectMenu());
        check(!menu->actions().first()->isEnabled(),"Context menu disables hollow on a multiselection");
    }
    e.history(false);bool undo=boxBytes==e.scene.doc.data();e.history(true);
    check(undo&&hollowBytes==e.scene.doc.data(),"Hollow undo and redo are single edits");
    e.history(false);
    check(e.makeHollow(-8)&&validShell()&&e.bounds().size()==V(144,112,80)&&qAbs(volume()-(144*112*80-128*96*64))<1,
          "Outward hollow preserves original cavity");
    e.history(false);e.rotate(32);
    check(e.makeHollow(8)&&validShell()&&qAbs(volume()-(128*96*64-112*80*48))<100,"Rotated hollow keeps the brush orientation");
    e.history(false);e.history(false);
    w.setTool(Select);
    int menus=0;auto savedMenu=e.contextMenu;
    e.contextMenu=[&](QPoint){++menus;};
    stroke(top,a,b,Qt::RightButton);
    check(!menus&&top->mapPoint({})!=top->rect().center(),"2D right drag pans without menu");
    top->frame();e.choose(-1);right(top,top->mapPoint({}));
    check(menus==1&&e.active(),"Short 2D right click selects the target and opens actions");
    w.page(1);view->frame();pause(100);view->grabFramebuffer();
    e.choose(-1);right(view,view->mapPoint({0,0,32}));
    check(menus==2&&e.active()&&e.face>=0,"Short 3D right click selects a face and opens actions");
    e.contextMenu=savedMenu;
    clear();w.setTool(Wall);
    view->camera({0,-240,192},90,-38);view->grabFramebuffer();
    auto va=view->mapPoint({-64,0,0}),vb=view->mapPoint({64,0,0});
    left(view,va);check(e.scene.objs.isEmpty(),"3D click on empty ground creates nothing");
    mouse(view,QEvent::MouseButtonPress,va,Qt::LeftButton);mouse(view,QEvent::MouseMove,vb,Qt::LeftButton);
    bool preview=e.draft.valid()&&e.undo.isEmpty();
    view->grabFramebuffer().save(dir.filePath("wall_3d.png"));
    w.cancelGesture();mouse(view,QEvent::MouseButtonRelease,vb,Qt::LeftButton);
    check(preview&&!e.draft.valid()&&e.undo.isEmpty(),"3D preview and cancellation on empty map");
    stroke(view,va,vb);
    check(e.active()&&e.bounds().size()==V(128,16,128)&&e.bounds().lo.z()==0,"3D ground wall with no existing geometry");
    clear();e.addBox({-160,-144,-9},{160,144,7});w.setTool(Wall);view->grabFramebuffer();
    va=view->mapPoint({-64,0,7});vb=view->mapPoint({64,0,7});
    left(view,va);bool noCube=e.scene.objs.size()==1;
    stroke(view,va,vb);
    check(noCube&&e.scene.objs.size()==2&&e.bounds().lo.z()==7&&e.bounds().size()==V(128,16,128),
          "3D wall sits flush on off-grid floor / "+display(str(e.bounds().lo))+" / "+display(str(e.bounds().size())));
    view->camera({0,-180,64},90,0);view->grabFramebuffer();
    stroke(view,view->mapPoint({-48,-8,32}),view->mapPoint({48,-8,112}));
    check(e.scene.objs.size()==3&&e.bounds().size()==V(96,16,80)&&e.bounds().hi.y()==-8,"3D vertical surface stroke sets wall height");
    clear();e.addBox({-112,-16,0},{-16,16,96});e.addBox({16,-16,0},{112,16,96});
    auto face=[&](int i,V n){
        const auto &fs=e.scene.objs.at(i).faces;
        for(int j=0;j<fs.size();j++)if(fs[j].normal==n)return j;
        return -1;
    };
    int j=face(0,{0,-1,0});
    auto side=[&](int i,int index)->const Node&{return e.scene.objs.at(i).side(std::as_const(e.scene.doc),index);};
    e.commit([&]{
        auto &src=e.scene.objs.at(0).side(e.scene.doc,j);
        src.set("material","SCP/map/metal3");src.set("uaxis","[0 0 -1 19] 0.375");src.set("vaxis","[-1 0 0 -7] 0.25");
        src.set("rotation","90");src.set("lightmapscale","8");
    });
    e.choose(-1);w.setTool(Paint);view->camera({0,-240,48},90,0);view->grabFramebuffer();
    auto source=view->mapPoint({-64,-16,48}),target=view->mapPoint({64,-16,48});
    auto old=e.scene.doc.data();auto id=side(1,j).get("id"),other=side(1,0).data();
    left(view,source);
    check(e.scene.doc.data()==old&&e.current==0&&e.face==j&&e.material=="SCP/map/metal3"&&w.material->currentText()==display(e.material),
          "3D left click samples the material and updates the inspector without changing VMF");
    right(view,target);
    bool copied=true;
    for(B key:QList<B>{"material","uaxis","vaxis","rotation","lightmapscale"})copied&=side(1,j).get(key)==side(0,j).get(key);
    check(copied&&side(1,j).get("id")==id&&side(1,0).data()==other&&e.face==j&&e.current==1,
          "3D right click copies exact mapping only to the chosen face");
    int count=e.undo.size();right(view,target);
    check(count==e.undo.size(),"Identical paint is a no-op");
    e.history(false);check(old==e.scene.doc.data(),"Undo face paint restores all settings");
    e.paint(1,0,false);
    const auto &f=e.obj().faces.at(0);
    check(qAbs(dot(cross(f.u,f.v),f.normal))>1&&side(1,0).get("rotation")=="90","Transferring UVs to perpendicular faces keeps both axes usable");
    e.history(false);
    w.page(0);pause(50);auto front=w.orth[1];front->frame(true);
    auto p=front->mapPoint({-64,0,48}),q=front->mapPoint({64,0,48});
    int back=face(0,{0,1,0});
    e.commit([&]{e.scene.objs.at(0).side(e.scene.doc,back).set("material","scp/map/whitewall");});
    old=e.scene.doc.data();left(front,p);bool sampled=e.face==back&&old==e.scene.doc.data();right(front,q);
    check(sampled&&e.current==1&&side(1,back).get("material")=="scp/map/whitewall"&&side(1,j).get("material")=="scp/map/concretefloor",
          "2D pick and paint use the face in the active projection");
    e.history(false);w.setTool(Select);e.choose(0);e.choose(1,true);
    bool buttons=w.groupButton->isEnabled()&&!w.ungroupButton->isEnabled();
    w.groupButton->click();e.choose(-1);left(front,p);
    check(buttons&&e.selected.size()==2&&!w.groupButton->isEnabled()&&w.ungroupButton->isEnabled(),"Toolbar groups and viewport reselects both members");
    w.ungroupButton->click();
    check(e.selectedGroups().isEmpty()&&e.scene.doc.find("world").index("group")<0&&w.groupButton->isEnabled(),"Toolbar ungroups all members");
    e.history(false);check(e.selectedGroups().size()==1,"Ungroup has one undo step");
    clear();e.addBox({-128,-8,0},{128,8,144});auto solidBefore=e.scene.doc.data();
    check(e.cutOpening(0,96,64,0,96)&&e.selected.size()==3&&e.scene.objs.size()==3,"Door opening creates two jambs and lintel");
    e.history(false);check(e.scene.doc.data()==solidBefore,"Door undo restores exact solid");
    check(e.cutOpening(0,96,64,32,64)&&e.selected.size()==4&&e.scene.objs.size()==4,"Window retains sill");
    e.history(false);check(!e.cutOpening(0,120,160,0,96)&&e.scene.doc.data()==solidBefore,"Invalid opening cannot alter document");
    auto reshaped=SolidOps::reshape(e.obj(),e.node(),-1,{-128,-8,144},{0,0,16});
    check(reshaped.kind=="solid","Vertex move builds convex hull");
    e.applyShape(reshaped);
    check(qAbs(e.obj().box.hi.z()-160)<.02f&&e.obj().faces.size()==7,QString("Corner edit splits non-planar face, z=%1, faces=%2").arg(e.obj().box.hi.z(),0,'g',9).arg(e.obj().faces.size()));
    if(e.dirty()&&e.scene.doc.data()!=solidBefore)e.history(false);
    w.page(1);view->camera({0,-260,72},90,0);view->grabFramebuffer();
    e.choose(-1);auto mid=view->mapPoint({0,-8,72});
    mouse(view,QEvent::MouseMove,mid,Qt::NoButton);
    check(view->hoverId==0,"Hover targets brush without selection");
    e.choose(0);w.shapeAction->trigger();e.grid=8;
    stroke(view,mid,mid+QPointF(0,-32));
    check(e.obj().box.lo.y()<-8&&e.obj().box.hi.y()==8,"3D face drag offsets one plane");
    if(e.obj().box.lo.y()<-8)e.history(false);
    auto corner=view->mapPoint({-128,-8,144});
    stroke(view,corner,corner+QPointF(0,-28),Qt::LeftButton,Qt::ShiftModifier);
    check(e.obj().box.hi.z()>144,"3D vertex drag changes height");
    w.shapeAction->trigger();
    clear();e.addBox({-96,0,0},{-1,16,128});e.addBox({1,0,0},{96,16,128});
    auto gaps=SolidOps::gaps(e.scene,0,e.scene.objs.first().box);
    check(gaps.size()==1&&(gaps.first().a-gaps.first().b).length()==2,"Live gap detection measures two units");
    e.load(demo());w.refresh(true);view->camera({-282,34,92},-6,-6);
    e.lit=true;e.markers=false;view->grabFramebuffer();
    wait([&]{return view->loaded();},10000);
    check(view->loaded(),"Texture uploads completed before lighting preview");
    auto litView=view->grabFramebuffer();litView.save(dir.filePath("lighting.png"));
    check(view->validScene()&&view->depthAvailable(),"OpenGL lighting and depth shaders available "+view->depthStatus());
    check(view->packedCount()>0,"SCP MRAO texture uploaded");
    view->occlusion=false;auto noAO=view->grabFramebuffer();check(noAO!=litView,"SSAO changes viewport");
    view->castShadows=false;auto noShadow=view->grabFramebuffer();check(noAO!=noShadow,"Shadow cube occludes light");
    view->pbr=false;check(view->grabFramebuffer()!=noShadow,"PBR maps change shading");
    view->occlusion=view->castShadows=view->pbr=true;e.markers=true;
    #include "workshop_test.inl"
    clear();
}
