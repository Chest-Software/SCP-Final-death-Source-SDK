// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
{
    w.libraryRoot=dir.filePath("Library");
    clear();e.grid=8;
    check(e.stairs({0,0,0},8,96,16,8,0)&&e.selected.size()==8&&e.bounds().size()==V(128,96,64),"Grouped staircase dimensions");
    QDir lib(w.storage("Prefabs"));lib.mkpath(".");w.starterPrefabs(lib);
    auto samples=lib.entryList({"*.vmf"},QDir::Files);bool valid=samples.size()==4;
    for(auto &f:samples){auto scene=Scene::load(lib.filePath(f));valid&=scene.error.isEmpty()&&!scene.objs.isEmpty();}
    check(valid,"Four built-in prefabs load as VMF");
    auto prefab=dir.filePath("stairs.vmf");saveFile(prefab,e.prefabData());
    check(e.insertPrefab(Scene::load(prefab),{200,0,0})&&e.selected.size()==8&&e.bounds().lo.x()==200,"Prefab insertion with bounds and new IDs");
    e.history(false);check(e.scene.objs.size()==8,"Prefab undo is atomic");
    e.history(false);check(e.scene.objs.isEmpty(),"Staircase undo is atomic");
    clear();e.addBox({0,0,0},{16,64,96});e.addBox({50,0,0},{66,64,96});
    w.setTool(Wall);
    e.previewBrush({16,30,0},{48,30,0},2);
    check(e.draft.size.x()==34,"New wall snaps to off-grid end");
    e.previewBrush({16,30,0},{48,30,0},2,1,true);
    check(e.draft.size.x()==32,"Alt bypasses wall alignment");
    e.finishBrush(false);w.setTool(Select);
    auto moved=e.alignWalls(e.bounds(),{-32,0,0},{-32,0,0});
    check(moved==V(-34,0,0),"Magnet closes an off-grid wall gap");
    e.commit([&]{e.scene.doc.child("visgroups").kids.append(Node{"visgroup",{{"name","Test"},{"visgroupid","4"}}});});
    e.assignLayer("4",true);
    QTimer::singleShot(120,[&]{
        auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!d)return;
        auto t=d->findChild<QTreeWidget*>();if(t&&t->topLevelItemCount()){
            t->topLevelItem(0)->setCheckState(2,Qt::Checked);
            t->topLevelItem(0)->setCheckState(1,Qt::Unchecked);
        }
        d->accept();
    });
    w.layers();check(!e.active()&&!e.editable(1)&&e.scene.objs.at(1).layerHidden,"Layer hides and locks selection");
    e.history(false);check(e.scene.objs.at(1).locked&&!e.scene.objs.at(1).layerHidden,"Independent layer visibility and lock");
    e.history(false);check(e.editable(1),"Undo layer lock");
    w.lua->setPlainText("return 314");w.lua->document()->setModified(true);
    auto original=e.scene.doc.data();check(w.backup(),"Write recovery snapshot");
    auto recovery=QDir(w.storage("Recovery")).entryList({"*.recover"},QDir::Files);
    clear();w.lua->clear();w.lua->document()->setModified(false);
    check(recovery.size()==1&&w.restoreBackup(w.storage("Recovery")+"/"+recovery.first())&&e.scene.doc.data()==original&&w.lua->toPlainText()=="return 314"&&w.path.isEmpty()&&e.dirty(),"Restore unsaved VMF and Lua as a new document");
    w.lua->clear();w.lua->document()->setModified(false);clear();
    e.commit([&]{e.scene.insert(e.scene.entity("logic_relay",{0,0,32}));e.scene.insert(e.scene.entity("logic_relay",{128,0,32}));},true);
    check(e.connectEntities(0,1,"OnTrigger","Trigger","",.5f,true)&&view->linkCount()==1,"Link generates targetname and visual connection");
    auto wires=dir.filePath("relay.vmf");saveFile(wires,e.prefabData());
    check(e.insertPrefab(Scene::load(wires),{256,0,0})&&view->linkCount()==2,"Prefab remaps internal outputs without cross-wiring");
    clear();w.page(1);e.addBox({-128,-8,0},{128,8,144});w.setTool(Paint);
    view->camera({0,-240,72},90,0);view->grabFramebuffer();
    auto pt=view->mapPoint({0,-8,72});auto saved=e.scene.doc.data();
    for(auto flags:{Qt::KeyboardModifiers(Qt::AltModifier),Qt::AltModifier|Qt::ShiftModifier,Qt::AltModifier|Qt::ControlModifier}){
        stroke(view,pt,pt+QPointF(41,15),Qt::LeftButton,flags);
        check(e.scene.doc.data()!=saved,"UV drag modifies mapping");
        if(e.scene.doc.data()!=saved)e.history(false);
        check(e.scene.doc.data()==saved,"Undo UV drag");
    }
    w.setTool(Select);w.quickButtons["uv"]->click();pause(80);view->grabFramebuffer();
    pt=view->mapPoint({0,-8,72});
    for(int mode=1;mode<=3;mode++){
        w.uvButtons[mode]->click();stroke(view,pt,pt+QPointF(42,15));
        check(view->mouseUV==mode-1&&e.scene.doc.data()!=saved,"Mouse-only UV toolbar drag");
        if(e.scene.doc.data()!=saved)e.history(false);
    }
    w.grab(QRect(0,0,w.width(),190)).save(dir.filePath("bar.png"));
    w.quickButtons["uv"]->click();w.quickButtons["multi"]->click();check(e.multiClick&&e.tool==Select,"Additive mouse selection button");
    w.quickButtons["multi"]->click();w.quickButtons["magnet"]->click();check(!e.magnet,"Magnet button changes editor state");w.quickButtons["magnet"]->click();
    w.quickButtons["links"]->click();check(!view->showLinks,"Toggle I/O wires");w.quickButtons["links"]->click();
    w.resize(1030,720);pause(100);w.grab(QRect(0,0,w.width(),190)).save(dir.filePath("compact.png"));
    check(w.quickBar->width()<=1030&&w.width()<=1030,"Quick toolbar fits minimum window");
    w.resize(1480,860);pause(70);
    clear();e.addBox({-512,-512,-16},{512,512,0});e.addBox({32,-64,0},{48,64,128});
    view->camera({0,0,92},0,0);w.quickButtons["F12"]->click();pause(560);
    check(view->walking&&w.quickButtons["F12"]->isChecked()&&w.viewControls->currentIndex()==2,"Walk button switches to movement controls");
    check(view->walking&&qAbs(view->eye().z()-64)<.2f&&view->canStand({0,0,64})&&!view->canStand({24,0,64}),"Walking lands on floor, hull cannot pass through wall");
    auto controls=w.viewControls->currentWidget()->findChildren<QToolButton*>();
    for(auto b:controls)if(b->text()=="↑"){
        mouse(b,QEvent::MouseButtonPress,b->rect().center(),Qt::LeftButton);
        pause(400);
        mouse(b,QEvent::MouseButtonRelease,b->rect().center(),Qt::LeftButton);
    }
    check(view->eye().x()>10&&view->eye().x()<=16.01f,"Mouse walk control stops at solid wall");
    w.grab(QRect(0,0,w.width(),160)).save(dir.filePath("walkbar.png"));
    w.quickButtons["F12"]->click();check(!view->walking&&!w.quickButtons["F12"]->isChecked(),"Walk button returns to editing");
    clear();auto many=emptyScene();
    for(int i=0;i<300;i++){V p((i%30)*128-1900,(i/30)*128,0);many.insert(many.block(p,p+V(48,48,96),"scp/map/concretefloor"));}
    many.index();e.load(many);w.refresh(true);view->camera({0,0,48},0,0);view->grabFramebuffer();
    check(view->culled>0,"Frustum skips offscreen material cells");
    clear();
    QTimer::singleShot(750,[&]{
        auto dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dlg)return;
        for(auto slider:dlg->findChildren<QSlider*>())if(slider->maximum()==360)slider->setValue(105);
        auto gl=dlg->findChild<QOpenGLWidget*>();if(gl)gl->grabFramebuffer().save(dir.filePath("preview.png"));
        dlg->accept();
    });
    check(!w.modelBrowser().isEmpty(),"Select model from 3D browser");
    clear();
}