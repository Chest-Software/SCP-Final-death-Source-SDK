// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
static int selfTest(QApplication &app,Window &w,const QString &folder){
    w.testing=true;w.show();w.resize(1480,860);
    QDir dir(folder);dir.mkpath(".");
    QFile log(dir.filePath("check.txt"));log.open(QIODevice::WriteOnly|QIODevice::Text);QTextStream out(&log);
    int failures=0;
    auto check=[&](bool ok,QString name){out<<(ok?"PASS   ":"FAIL   ")<<name<<Qt::endl;if(!ok)failures++;};
    auto wait=[&](auto pred,int ms){
        QElapsedTimer t;t.start();do{app.processEvents(QEventLoop::AllEvents,20);QThread::msleep(12);}while(!pred()&&t.elapsed()<ms);
    };
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    if(app.arguments().at(1)=="--check-lights"){
        w.e.load(demo()); w.setTool(Light);
        auto box=w.findChild<QComboBox*>("lightKind");
        if(!box)return 1;
        check(!box->isHidden()&&box->currentIndex()==0&&box->count()==2,"Light selector");
        for(int i:{0,1,0}){
            box->setCurrentIndex(i);w.e.addEnt(V(32,128,80));
            check(w.e.obj().cls==(i?"light":"light_dynamic"),"Light class");
            check(!w.e.node().get(i?"_zero_percent_distance":"distance").isEmpty(),"Light defaults");
        }
        w.e.lampPreset=1;w.e.lampGroup="lab";w.e.lampAuto=true;w.e.addEnt(V(10,60,136));
        check(w.e.node().get("powergroup")=="lab"&&w.e.node().get("spotlight_radius")=="28","Group and area");
        check(w.e.node().get("distance").toInt()>=144&&w.e.node().get("brightness").toInt()>0,"Room balancing");
        w.e.lampPreset=3;w.e.addEnt(V(30,60,136));
        check(w.e.node().get("powerbackup")=="1","Emergency circuit");
        w.e.choose(-1);w.lampReport();check(!w.log->toPlainText().isEmpty(),"Light report");
        w.setTool(Select);check(box->isHidden(),"Selection hides light selector");
        return failures;
    }
    if(app.arguments().at(1)=="--check-ui"){
        QTemporaryDir sandbox(dir.absoluteFilePath("ui-XXXXXX"));
        if(!sandbox.isValid())return 1;
        sandbox.setAutoRemove(false);
        QString name="mallet_ui_probe",base=sandbox.filePath(name),root=sandbox.filePath("scp");
        out<<root<<Qt::endl;
        w.path=base+".vmf";w.e.load(demo());w.page(2);w.scripts->setCurrentIndex(1);
        w.lua->insertPlainText("print('[MapUIQA] SERVER')");
        w.clientLua->insertPlainText(R"lua(local map=...
print("[MapUIQA] CLIENT",map.name)
ui.ReplaceHTML("hud.CHudSCPStatus",map.html,function(doc)
    doc:SetData({title="MALLET / SOURCE UI"})
    print("[MapUIQA] HTML",doc:GetElementById("title"):GetStyle("color"))
end))lua");
        w.html->insertPlainText("<body><div id=\"title\"></div></body>");
        w.css->insertPlainText("#title { position:absolute; left:36px; bottom:62px; width:310px; height:60px; padding:16px; background:#10202a; color:#75efd2; font-size:24px; }");
        check(w.scriptsDirty()&&w.validate()&&w.save()&&!w.scriptsDirty(),"Save four script editors");
        w.loadUI();w.loadUI(base);
        check(w.clientLua->toPlainText().contains("MapUIQA")&&w.css->toPlainText().contains("75efd2"),"Reopen companion files");
        check(w.prepareUI(base,w.assets).isEmpty()&&w.assets.html.contains("style.css"),"Link stylesheet");
        auto bsp=readFile(w.game+"/maps/mallet_lab.bsp"),code=readFile(base+".lua");
        if(bsp.isEmpty())bsp="VBSP-test";
        check(w.publish(root,name,bsp,code)&&w.publish(root,name,bsp,code),"Publish twice");
        check(readFile(root+"/lua/mallet/"+name+".client.approved")==w.assets.client
            &&readFile(root+"/ui/maps/"+name+"/style.css")==w.assets.css,"Client approval and CSS");
        check(w.installUI(root,name,{})&&!QFile::exists(root+"/lua/game/client/mallet_"+name+".lua")
            &&!QFile::exists(root+"/ui/maps/"+name+"/index.html"),"Remove stale UI");
        check(w.publish(root,name,bsp,code)&&!w.installUI(root,"../escape",w.assets),"Reinstall and reject unsafe paths");
        Window::MapUI broken;
        broken.html="<body>oops";
        check(!w.validateUI(base,broken).isEmpty(),"Incomplete HTML rejected");
        broken.html="<link rel=\"stylesheet\" href=\"mallet_ui_probe.css\"><body>ok</body>";
        broken.css="body {}";
        check(w.validateUI(base,broken).isEmpty()&&broken.html.count("style.css")==1,"Relative CSS link normalized once");
        saveFile(base+".client.lua","local = 1");
        check(!w.prepareUI(base,broken).isEmpty(),"Invalid client syntax rejected");
        saveFile(base+".client.lua",w.assets.client);
        return failures;
    }
    // ---> Chest-Software
    if(app.arguments().at(1)=="--check-fast"){
        QTemporaryDir scratch(dir.absoluteFilePath("maps-XXXXXX"));
        if(!scratch.isValid())return 1;
        w.options={};w.expert=false;
        QString base=scratch.filePath("mallet_fast");
        auto s=demo();w.path=base+".vmf";w.e.load(s);w.reference=s;
        auto run=[&](Window::Speed speed){
            w.compile(false,false,speed,192);
            wait([&]{return !w.busy;},45000);
            out<<w.log->toPlainText()<<Qt::endl;
        };
        w.options.light=1;w.options.bounces=0;
        saveFile(w.path,s.doc.data());
        run(Window::Speed::Normal);
        B bsp=readFile(base+".bsp");
        check(lumpSize(bsp,14)>0&&lumpSize(bsp,4)>0&&lumpSize(bsp,8)>0,"initial F9 with VIS and light");
        if(bsp.isEmpty())return 1;
        auto &map=w.e.scene;
        auto added=map.entity("info_target",{0,24,48});added.set("targetname","mallet_new_target");
        map.insert(added);map.index();++w.e.serial;
        auto box=FastMap::changes(s,map);
        check(box.valid()&&box.center()==V(0,24,48),"added entity bounds");
        Scene region;QString desc;
        check(FastMap::region(map,box,96,region,desc).isEmpty()&&region.objs.size()<map.objs.size(),"subset omits distant objects");
        w.options.light=0;w.options.bounces=2;
        run(Window::Speed::Area);
        auto preview=readFile(base+".bsp");
        check(lumpSize(preview,14)>0&&preview!=bsp&&readFile(w.path)==s.doc.data(),"area replaces main BSP and preserves VMF");
        check(QDir(scratch.path()).entryList(QDir::Dirs|QDir::NoDotAndDotDot).isEmpty(),"no output subdirectories");
        check(!w.log->toPlainText().contains(" -fast ")&&w.log->toPlainText().contains("-bounce 2"),"full VIS and configured lighting");
        check(lumpSize(preview,4)>0&&lumpSize(preview,8)>0&&lumpSize(preview,53)>0,"area VIS and baked LDR/HDR");
        check(preview.contains("mallet_new_target")&&!preview.contains("mallet_actor"),"subset contains change without distant entity");
        check(w.stamp==std::nullopt&&FastMap::Stamp(map.doc,w.game,w.bin+"/vbsp.exe",0).mode(readFile(base+".mallet.cache"),preview).isEmpty(),"area cannot reuse full BSP cache");
        if(!saveFile(base+".bsp",bsp))return 1;
        run(Window::Speed::Update);
        auto updated=readFile(base+".bsp");
        check(w.patchFlag=="-onlyents"&&FastMap::preserved(bsp,updated)&&updated.contains("mallet_new_target")&&readFile(base+".bsp.bak")==bsp,"entity patch and backup");
        auto prev=map;
        map.doc.kids.last().set("origin","192 24 48");map.index();
        auto moved=FastMap::changes(prev,map);
        check(moved.lo.x()<0&&moved.hi.x()>192,"old and new bounds");
        map.doc.kids.removeLast();map.index();++w.e.serial;
        check(FastMap::changes(prev,map).valid(),"deleted bounds");
        run(Window::Speed::Update);
        check(w.patchFlag=="-onlyents"&&!readFile(base+".bsp").contains("mallet_new_target"),"entity removal");
        map.insert(map.block({0,0,0},{32,32,32},"tools/toolsnodraw"));map.index();++w.e.serial;
        run(Window::Speed::Update);
        check(w.patchFlag.isEmpty()&&readFile(base+".bsp")!=bsp,"geometry rebuild");
        auto cache=readFile(base+".mallet.cache");B current=readFile(base+".bsp");
        check(w.stamp&&w.stamp->mode(cache,current)=="skip"&&w.stamp->mode(cache,current+"x").isEmpty(),"unchanged and external BSP");
        auto prop=map.entity("prop_static",{10,20,80});prop.set("model","models/props_c17/oildrum001.mdl");
        map.insert(prop);map.index();++w.e.serial;
        run(Window::Speed::Update);
        check(w.patchFlag=="-onlyprops"&&readFile(base+".bsp")==current&&w.log->toPlainText().contains("отклонил"),"reject invalid static model");
        map.doc.kids.last().set("model","models/props_foliage/rock_coast02a.mdl");map.index();++w.e.serial;
        run(Window::Speed::Update);
        check(w.patchFlag=="-onlyprops"&&readFile(base+".bsp").contains("rock_coast02a.mdl"),"static props added to BSP");
        out<<"Failures  "<<failures<<Qt::endl;return failures;
    }
    auto pause=[&](int ms){wait([]{return false;},ms);};
    if(qEnvironmentVariableIntValue("MALLET_TEST_DWM")){
        QString root=dir.absoluteFilePath("../server-test/scp");w.page(3);pause(220);
        check(w.live->launch(root,"mallet_lab",autoExe(QFileInfo(root).absolutePath()),true),"Launch SCP");
        wait([&]{return w.live->attached()||!w.live->active();},22000);
        check(w.live->attached(),"Win32 child window embedded in test tab");
        pause(9600);check(w.live->attached()&&w.live->focusTest(),"Game input focus after loading");
        w.live->testForward(true);pause(1250);w.live->testForward(false);pause(850);
        w.live->stop();wait([&]{return !w.live->active();},8000);check(!w.live->active(),"Stop game");w.page(1);
    }
    #include "gestures_test.inl"
    #include "construction_test.inl"
    #include "workspace_test.inl"
    if(app.arguments().at(1)!="--check"){out<<"Failures  "<<failures<<Qt::endl;return failures;}
    QString base=dir.absoluteFilePath("mallet_lab");auto sample=appDir()+"/maps/mallet_lab";
    saveFile(base+".vmf",demo().doc.data());saveFile(base+".lua",readFile(sample+".lua"));sample=base;
    w.open(base+".vmf");wait([&]{return !w.loading;},4500);w.world->grabFramebuffer();
    wait([&]{return w.world->textured()>=11;},5500);
    auto &e=w.e;int n=e.scene.objs.size();
    check(n>0,"VMF / "+QString::number(n)+" objects");check(w.world->validScene()&&w.world->textured()>=11,QString("OpenGL / textures %1").arg(w.world->textured()));
    check(w.validate()&&!checkLua(w.game,"local bad = )").isEmpty(),"Lua positive + negative");
    if(n<2)return 2;
    w.open(sample+".vmf",1,true);wait([&]{return !w.loading;},3500);pause(380);
    check(e.active()&&e.obj().playerStart()&&w.world->editorDraws()>0,"Default launch frames the selected player start");
    check(w.dims[2]->text().toFloat()>70&&w.dims[2]->text().size()<=5,"Inspector shows readable player model height");
    e.choose(-1);w.world->spawn();pause(90);
    {
        int start=-1,dm=-1;
        for(int i=0;i<e.scene.objs.size();i++){
            auto &o=e.scene.objs.at(i);
            if(o.cls=="info_player_start")start=i;
            if(o.cls=="info_player_deathmatch")dm=i;
        }
        check(start>=0&&dm>=0&&e.scene.objs.at(start).playerStart()&&e.scene.objs.at(dm).playerStart(),
              "Player start and deathmatch use the Hammer playerstart mesh");
        if(start>=0&&dm>=0){
            auto original=e.scene.doc.data();auto &view=*w.world;
            auto origin=vec(e.scene.objs.at(start).node(std::as_const(e.scene.doc)).get("origin"));
            auto player=e.scene.objs.at(start);
            check(player.model.isEmpty()&&player.studio&&player.box.size().z()>70&&player.box.size().z()<74&&player.position()==origin,
                  "Full-size player helper at entity origin, no model key");
            check((view.eye()-origin-V(0,0,60)).length()<.01,"F6 camera starts at eye height independent of model bounds");
            wait([&]{return view.loaded();},4000);
            view.camera(V(-154,-16,64),163,-9);pause(140);
            auto shot=view.grabFramebuffer();shot.save(dir.filePath("players.png"));w.grab().save(dir.filePath("players_ui.png"));
            int draws=view.editorDraws();
            w.helpers->click();auto hidden=view.grabFramebuffer();
            check(draws>=2&&shot!=hidden&&view.editorDraws()==0,"FGD button toggles 3D helper meshes");
            auto click=[&](V at){
                auto pt=view.mapPoint(at);
                for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                    QMouseEvent ev(type,pt,view.mapToGlobal(pt),Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(&view,&ev);
                }
            };
            click(origin+V(0,0,45));check(e.current!=start,"Hidden helpers do not intercept clicks");e.choose(-1);
            w.helpers->click();e.showModels=false;view.grabFramebuffer();
            check(view.editorDraws()>=2,"MDL display and FGD helpers are independent");
            e.showModels=true;click(origin+V(0,0,45));
            check(e.current==start,"Click selects the player by mesh in 3D");
            e.choose(start);view.frame();pause(140);view.grabFramebuffer().save(dir.filePath("start_selected.png"));
            w.grab().save(dir.filePath("start_ui.png"));
            check(e.selectionPosition()==origin&&e.node().get("model").isEmpty()&&e.scene.doc.data()==original,"Selection, camera and display leave VMF bytes intact");
            e.rotate(90);
            check((e.obj().pose.mapVector(axis(0))-axis(1)).length()<.001&&(e.obj().position()-origin).length()<.001,"Rotation faces +Y and keeps player's feet fixed");
            e.history(false);e.move({16,0,0});
            check((e.obj().position()-origin-V(16,0,0)).length()<.01&&!e.scene.doc.data().contains("models/editor/playerstart"),"Move changes origin without serializing the editor mesh");
            e.history(false);e.choose(dm);view.spawn();view.grabFramebuffer();
            check((view.eye()-e.obj().position()-V(0,0,60)).length()<.01&&view.editorDraws()<view.editorModelCount(),"F6 uses selected spawn and avoids drawing the enclosing model");
            e.choose(-1);view.spawn();pause(60);
            auto oldClass=e.classname;e.classname="info_player_combine";w.setTool(Entity);
            view.camera(V(-92,0,90),0,-60);view.grabFramebuffer();
            click(V(-40,0,0));
            check(e.active()&&e.obj().playerStart()&&std::abs(e.obj().position().z()-1)<.01f&&e.obj().model.isEmpty(),
                  "Place a new player start on the floor with one unit of clearance");
            if(e.dirty())e.history(false);
            check(e.scene.doc.data()==original,"Undo placement restores the original map");
            e.classname=oldClass;w.setTool(Select);e.choose(-1);view.spawn();pause(60);
        }
    }
    e.choose(-1);pause(100);auto iconsOn=w.world->grabFramebuffer();int shown=w.world->iconCount();
    e.markers=false;auto iconsOff=w.world->grabFramebuffer();
    check(iconsOn!=iconsOff&&shown>0&&w.world->iconCount()==0,"Editor icons toggle, depth-tested");
    e.markers=true;w.world->grabFramebuffer();pause(120);w.grab().save(dir.filePath("scene.png"));
    int cube=35;
    for(int i=0;i<e.scene.objs.size();++i)if((e.scene.objs.at(i).center()-V(46,-140,34)).length()<.2f){cube=i;break;}
    e.choose(cube);pause(110);
    w.world->grabFramebuffer().save(dir.filePath("handles.png"));
    w.page(0);pause(360);e.choose(cube);pause(110);w.grab().save(dir.filePath("ortho.png"));
    w.frame();pause(100);w.grab().save(dir.filePath("size.png"));
    e.cycle();pause(100);w.grab().save(dir.filePath("turn.png"));
    e.cycle();pause(100);w.grab().save(dir.filePath("shear.png"));
    w.page(2);pause(220);w.grab().save(dir.filePath("script.png"));
    w.open(base+".vmf");wait([&]{return !w.loading;},3500);w.page(0);pause(120);
    auto source=e.scene.doc.data();
    e.addBox({-32,-32,0},{32,32,64});check(e.active()&&e.obj().faces.size()==6,"New solid");
    e.move({16,0,0});e.rotate(90);check(e.obj().center().distanceToPoint({16,0,32})<.01,"Move and rotation");
    e.split({16,0,0},{16,64,0},2);check(e.selected.size()==2&&e.scene.objs.size()==n+2,"Split");
    e.group();int member=e.current;e.choose(member);e.selectGroup();check(e.selected.size()==2,"VMF group");e.ungroup();
    e.tie("func_detail");check(e.obj().faces.size()==12,"Tie to func_detail");e.untie();
    e.copy();e.paste();check(e.selected.size()==2&&e.scene.objs.size()==n+4,"Duplicate");e.erase();
    while(!e.undo.isEmpty())e.history(false);check(source==e.scene.doc.data(),"Undo roundtrip");e.history(true);e.history(false);
    e.tool=Light;e.addEnt({1,2,3});e.property("distance","123");check(e.node().get("distance")=="123","Light");
    w.save();auto s=Scene::load(base+".vmf");check(s.doc.data()==e.scene.doc.data(),"Save & reload");
    e.history(false);e.history(false);w.save();
    w.compile(false);wait([&]{return !w.busy;},90000);saveFile(dir.filePath("compile.txt"),w.log->toPlainText().toUtf8());
    B bsp=readFile(base+".bsp");check(lumpSize(bsp,8)>0&&lumpSize(bsp,53)>0,QString("Lightmaps LDR %1 HDR %2").arg(lumpSize(bsp,8)).arg(lumpSize(bsp,53)));check(bsp.startsWith("VBSP")&&w.log->toPlainText().contains("Готово"),"VBSP + VVIS + VRAD");
    check(w.publish(folder+"/sandbox","mallet_lab",bsp,readFile(base+".lua")),"Publish into isolated game directory");
    for(QString f:{"background_scp049","hgg","rp_scp_site19"}){
        QElapsedTimer t;t.start();Scene map=Scene::load(w.game+"/maps/"+f+".vmf");qint64 elapsed=t.elapsed();
        int bad=0;for(auto &o:map.objs)if(!o.box.valid())bad++;
        auto data=map.doc.data();
        if(f=="rp_scp_site19"){
            auto old=map;map.showHidden=true;map.index(&old);
            int extra=0,invalid=0;for(auto &o:map.objs)if(o.hidden){extra++;if(!o.box.valid())invalid++;}
            check(extra==607&&invalid==0&&map.doc.data()==data,"Hidden groups + nested solids; original preserved");
            map=old;
        }
        check(map.error.isEmpty()&&bad==0&&Parser(data).parse().data()==data,QString("%1 / %2 editable objects / %3 ms").arg(f).arg(map.objs.size()).arg(elapsed));
    }
    w.log->hide();pause(80);
    for(QString f:{"hgg","background_scp049"}){
        w.open(w.game+"/maps/"+f+".vmf");wait([&]{return !w.loading;},6000);w.page(1);w.world->grabFramebuffer();
        wait([&]{return w.world->loaded();},6000);pause(150);
        if(f=="hgg"){
            check(w.world->modelCount()==234&&w.world->spriteCount()==64,"HGG 234 MDL and 64 sprites");
            int doorCount=0,spawns=0,spots=0,nodes=0;QSet<B> iconNames;
            for(auto &o:std::as_const(e.scene.objs)){
                if(o.point&&!o.studio&&!o.sprite&&!w.editorIcons.image(o).isNull())iconNames.insert(w.editorIcons.path(o));
                if(!o.studio)continue;
                if(o.playerStart())spawns++;
                if(o.helperPath=="models/editor/spot.mdl")spots++;
                if(o.helperPath=="models/editor/ground_node.mdl")nodes++;
                auto local=o.studio->box;
                if(o.model.endsWith("/door01.mdl")&&std::abs(local.lo.x()+4.377)<.02&&std::abs(local.hi.y()-29.675)<.02)doorCount++;
                if(o.model.endsWith("/door02.mdl")&&std::abs(local.lo.x()-.12)<.02&&std::abs(local.lo.y()+33.2)<.02)doorCount++;
            }
            check(doorCount==24,"All 24 HGG door meshes match closed MDL bounds");
            check(iconNames.contains("editor/light")&&iconNames.contains("editor/env_cubemap")&&iconNames.contains("editor/logic_branch"),"FGD sprites from game archives");
            check(spawns==1&&spots==74&&nodes==8&&w.world->editorModelCount()>=83,"HGG 1 player start, 74 spotlights, 8 ground nodes");
            check(w.world->lightCount()==148,"All light sources retained with 3D helpers");
            w.world->camera(V(-330,-5556,-584),180,-3);e.markers=true;pause(120);
        }else check(w.world->modelCount()==7,"Background 7 MDL");
        auto shot=w.world->grabFramebuffer();shot.save(dir.filePath(f+"_scene.png"));w.grab().save(dir.filePath(f+"_ui.png"));
        check(w.world->modelDraws()>0,QString("Model draws %1").arg(w.world->modelDraws()));
        if(f=="hgg"){
            w.world->camera(V(-2220,-5487,-579),-90,0);pause(150);
            w.world->grabFramebuffer().save(dir.filePath("door01.png"));w.grab().save(dir.filePath("door_ui.png"));
            w.world->camera(V(-1411,-5648,-582),-90,0);pause(150);w.world->grabFramebuffer().save(dir.filePath("door02.png"));
            w.world->camera(V(-1490,-5526,-563),160,-3);pause(120);
            w.world->grabFramebuffer().save(dir.filePath("icons.png"));w.grab().save(dir.filePath("icons_ui.png"));e.markers=false;
            w.world->grabFramebuffer().save(dir.filePath("hall.png"));w.grab().save(dir.filePath("hall_ui.png"));
            shot=w.world->grabFramebuffer();e.showModels=false;auto none=w.world->grabFramebuffer();check(shot!=none,"Rendered models change frame");e.showModels=true;
            e.showTools=true;w.world->grabFramebuffer().save(dir.filePath("tools.png"));check(w.world->toolTriangles()>0,"Tool brushes rendered");e.showTools=false;
            auto key=[&](int code,int scan){
                V before=w.world->eye();QKeyEvent down(QEvent::KeyPress,code,Qt::NoModifier,scan,0,0);QApplication::sendEvent(w.world,&down);pause(130);
                QKeyEvent up(QEvent::KeyRelease,code,Qt::NoModifier,scan,0,0);QApplication::sendEvent(w.world,&up);
                auto vec=w.world->eye()-before;pause(50);return vec;
            };
            auto en=key(Qt::Key_W,0x11),ru=key(0x426,0x11),left=key(0x424,0x1e),up=key(0x423,0x12);
            check(en.x()<-1&&ru.x()<-1&&left.y()<-1&&up.z()>1,"Flight WASD + Cyrillic + rise");
            QString temp=dir.absoluteFilePath("hgg.vmf");saveFile(temp,readFile(w.path));
            if(w.hasLua)saveFile(baseOf(temp)+".lua",readFile(baseOf(w.path)+".lua"));w.path=temp;
            w.compile(false);wait([&]{return !w.busy;},80000);
            auto rebuilt=readFile(dir.absoluteFilePath("hgg.bsp"));saveFile(dir.absoluteFilePath("hgg.log"),w.log->toPlainText().toUtf8());
            check(lumpSize(rebuilt,8)>0&&lumpSize(rebuilt,53)>0&&w.log->toPlainText().contains("Готово"),"HGG bake LDR and HDR");
        }
    }
    out<<"Failures  "<<failures<<Qt::endl;return failures;
}
