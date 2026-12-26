// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
{
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,dir.filePath("prefs"));
    w.compilerSettings(false);
    w.initFolder();
    auto root=dir.absoluteFilePath("Карты и Lua");
    QDir().mkpath(root+"/rooms");
    check(autoExe(root).isEmpty()&&!validExe(root),"Missing game requires manual selection");
    saveFile(root+"/hl2.exe",{});
    check(autoExe(root)==root+"/hl2.exe","Detect hl2 in path with spaces");
    saveFile(root+"/scpfd_win64.exe",{});
    check(autoExe(root)==root+"/scpfd_win64.exe"&&validExe(root+"/hl2.exe"),"Prefer SCP and allow explicit override");
    check(w.showLeak("1 2 3\r\n-4.5 0 6\n")&&!w.showLeak("bad\n"),"Parse pointfile and reject malformed input");
    for(auto view:w.orth)check(view->leak.size()==2&&view->leak.last()==V(-4.5f,0,6),"Leak path in orthographic view");
    auto base=root+"/rooms/example";
    saveFile(base+".vmf",demo().doc.data());
    saveFile(base+".lua","return 123");
    saveFile(root+"/single.lua","return 7");
    w.setMapsFolder(root);
    auto find=[&](QString f)->QTreeWidgetItem*{
        for(QTreeWidgetItemIterator it(w.files);*it;++it)if((*it)->data(0,Qt::UserRole).toString()==f)return *it;
        return nullptr;
    };
    auto pair=find(base+".lua");
    check(pair&&pair->parent()==find(base+".vmf")&&find(root+"/single.lua"),"Folder tree includes standalone scripts and nested VMF pairs");
    saveFile(root+"/added.lua","return 1");
    wait([&]{return find(root+"/added.lua")!=nullptr;},2500);
    check(find(root+"/added.lua"),"Automatic folder refresh");
    w.openEntry(base+".lua");wait([&]{return !w.loading;},3500);
    check(w.orth[0]->leak.isEmpty(),"Opening a map clears leak overlay");
    check(w.path==base+".vmf"&&w.inCode()&&w.lua->toPlainText()=="return 123","Lua opens its matching VMF");
    QTimer::singleShot(100,[&]{
        auto dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dlg)return;
        auto code=dlg->findChild<QPlainTextEdit*>();if(code)code->insertPlainText("-- test\n");
        for(auto b:dlg->findChildren<QToolButton*>())if(b->text().trimmed()=="Сохранить")b->click();
        dlg->reject();
    });
    w.openEntry(root+"/single.lua");
    check(readFile(root+"/single.lua").contains("-- test")&&w.lua->toPlainText()=="return 123"&&w.path==base+".vmf","Standalone Lua saves independently");
    auto args=Window::expandArgs("-game $game \"$path/$file.vmf\"",{{"$game",root},{"$path",root},{"$file","foo"}});
    check(args==QStringList{"-game",root,root+"/foo.vmf"},"Variables retain paths with spaces");
    QTimer::singleShot(160,[&]{
        auto dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dlg)return;
        auto tabs=dlg->findChild<QTabWidget*>();if(!tabs){dlg->reject();return;}
        tabs->setCurrentIndex(1);
        auto names=tabs->widget(1)->findChild<QComboBox*>();names->setCurrentIndex(2);
        dlg->grab().save(dir.filePath("expert.png"));
        for(auto b:dlg->findChildren<QToolButton*>())if(b->text().trimmed()=="Сохранить"){b->click();return;}
        dlg->reject();
    });
    w.compilerSettings(true);
    check(w.expert&&w.profileIndex==2&&!w.profiles.at(2).steps.at(2).enabled,"Expert profile survives settings roundtrip");
    if(app.arguments().at(1)=="--check-project"){
        w.compile(false);wait([&]{return !w.busy;},120000);
        auto journal=QString::fromUtf8(readFile(base+".mallet.log"));
        check(journal.contains("vbsp.exe")&&journal.contains("vvis.exe")&&journal.contains("Готово"),"Persistent compiler log");
        saveFile(dir.filePath("geometry.txt"),w.log->toPlainText().toUtf8());
        check(!w.busy&&readFile(base+".bsp").startsWith("VBSP")&&w.log->toPlainText().contains("VRAD отключён"),"Geometry profile builds without VRAD");
        if(!w.busy&&QFile::exists(base+".bsp")){
            w.profileIndex=3;w.compile(false);wait([&]{return !w.busy;},120000);
            saveFile(dir.filePath("lighting.txt"),w.log->toPlainText().toUtf8());
            auto baked=readFile(base+".bsp");
            check(!w.busy&&lumpSize(baked,8)>0&&lumpSize(baked,53)>0,"Lighting profile reuses BSP and writes LDR and HDR");
        }
    }
    if(!w.busy&&app.arguments().at(1)=="--check-project"){
        auto savedBsp=readFile(base+".bsp"),savedVmf=readFile(base+".vmf");
        w.compile(false,true);wait([&]{return !w.busy;},90000);
        check(!w.busy&&w.log->toPlainText().contains("VBSP не обнаружил утечки"),"Sealed preflight");
        Scene gap=emptyScene();
        auto wall=[&](V a,V b){gap.insert(gap.block(a,b,"tools/toolsnodraw"));};
        wall({-144,-144,-16},{144,144,0});wall({-144,-144,128},{144,144,144});
        wall({-144,-144,0},{-128,144,128});wall({-128,-144,0},{144,-128,128});
        wall({-128,128,0},{144,144,128});
        wall({128,-128,0},{144,-2,128});wall({128,2,0},{144,128,128});
        gap.insert(gap.entity("info_player_start",{0,0,32}));gap.index();
        auto direct=locateLeaks(gap,{{160,0,64},{136,0,64},{0,0,32}});
        check(!direct.isEmpty()&&direct.first().score==4&&direct.first().object>=5&&direct.first().other>=5,"Measure four-unit gap between actual brush faces");
        w.e.load(gap);w.refresh(true);
        w.compile(false,true);wait([&]{return !w.busy;},90000);
        check(!w.busy&&!w.sites.isEmpty()&&w.sites.first().score==4&&w.e.selected==QSet<int>{5,6},"VBSP pointfile selects both walls of a 4-unit leak");
        check(readFile(base+".bsp")==savedBsp&&readFile(base+".vmf")==savedVmf,"Preflight leaves VMF and BSP untouched");
        w.goSite(0,true);pause(150);w.world->grabFramebuffer().save(dir.filePath("leak.png"));
        w.goSite(0,false);pause(120);w.orth[0]->grab().save(dir.filePath("leak2d.png"));
        w.e.choose(5);w.e.copy();w.e.pasteSeries(3,V(16,0,0),0);
        check(w.e.selected.size()==3&&w.sites.isEmpty(),"Special paste creates a series and clears stale leak diagnosis");
        w.e.history(false);check(w.e.scene.objs.size()==gap.objs.size(),"Undo paste series in one step");
        QTimer::singleShot(120,[&]{
            auto dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dlg)return;
            auto list=dlg->findChild<QTreeWidget*>();
            if(list&&list->topLevelItemCount()){
                list->setCurrentItem(list->topLevelItem(0));
                for(auto b:dlg->findChildren<QToolButton*>())if(b->text().trimmed()=="К объекту"){b->click();return;}
            }
            dlg->reject();
        });
        w.reportMap(true);
        check(w.e.active()&&w.e.obj().cls=="info_player_start","Entity report selects spawn");
        w.e.choose(5);
        QTimer::singleShot(120,[&]{
            auto dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dlg)return;
            auto combos=dlg->findChildren<QComboBox*>();
            if(combos.size()==2){combos[0]->setCurrentText("tools/toolsnodraw");combos[1]->setCurrentText("test/metal");dlg->accept();}
            else dlg->reject();
        });
        w.replaceMaterial();
        check(w.e.scene.objs.at(5).faces.first().mat=="test/metal"&&w.e.scene.objs.at(6).faces.first().mat=="tools/toolsnodraw","Material replacement honors selection");
        w.e.history(false);check(w.e.scene.objs.at(5).faces.first().mat=="tools/toolsnodraw","Undo material replacement");
        auto broken=gap;broken.doc.child("world").kids.first().kids.clear();broken.index();
        auto issues=inspectMap(broken,*w.db);
        check(std::any_of(issues.cbegin(),issues.cend(),[](auto &i){return i.object==0&&i.error;}),"Invalid brush is a blocking diagnostic");
        w.clearLeak();w.page(0);
        w.stage=std::make_unique<QTemporaryDir>();
        w.stageBase=w.stage->filePath("missing");
        w.buildBase=root+"/missing";
        w.buildLog.setFileName(w.buildBase+".mallet.log");
        w.buildLog.open(QIODevice::WriteOnly);
        w.buildTime.start();w.busy=true;
        w.buildMessage("FIRST"+QString(3600,'\n')+"LAST");
        w.commands={{"tool",root+"/missing.exe",""}};
        w.nextStage();wait([&]{return !w.busy;},5000);
        auto failed=QString::fromUtf8(readFile(w.buildBase+".mallet.log"));
        check(failed.contains("FIRST")&&failed.contains("LAST")&&failed.contains("Не найден компилятор"),"Failure log survives display limit");
    }
    w.expert=false;
}
