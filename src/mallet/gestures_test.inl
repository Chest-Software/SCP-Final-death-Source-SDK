// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
    // Send real Qt mouse events so handle placement, drag thresholds and undo are tested together.
    {
        auto &e=w.e;
        auto event=[](QWidget *view,QEvent::Type type,QPointF pt,Qt::KeyboardModifiers mods=Qt::NoModifier){
            Qt::MouseButton changed=type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton;
            Qt::MouseButtons buttons=type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton;
            QMouseEvent ev(type,pt,view->mapToGlobal(pt),changed,buttons,mods);QApplication::sendEvent(view,&ev);
        };
        auto drag=[&](QWidget *view,QPointF from,QPointF to,Qt::KeyboardModifiers mods=Qt::NoModifier){
            event(view,QEvent::MouseButtonPress,from,mods);
            event(view,QEvent::MouseMove,to,mods);
            event(view,QEvent::MouseButtonRelease,to,mods);
        };
        auto click=[&](QWidget *view,QPointF p,Qt::KeyboardModifiers mods=Qt::NoModifier){drag(view,p,p,mods);};
        auto reset=[&]{
            e.load(emptyScene());e.scene.index();w.setTool(Select);
            e.addBox({-64,-32,-48},{64,32,48});
            for(auto v:w.orth)v->frame();
        };
        w.page(0);pause(100);
        for(int i=0;i<3;i++){
            reset();auto v=w.orth[i];int a=i==2?1:0,b=i==0?1:2;
            auto at=[&](V x){return v->mapPoint(x);};auto c=at({});
            auto from=e.bounds();e.choose(-1);click(v,c);
            check(e.active()&&e.handles==Handles::Size,QString("2D %1 select").arg(i));
            auto side=at(axis(a)*from.hi[a])+QPointF(10,0);
            auto offset=at(axis(a)*16)-c;
            drag(v,side,side+offset);
            check((e.bounds().hi-from.hi-axis(a)*16).length()<.02f&&e.bounds().lo==from.lo,QString("2D %1 side handle; opposite edge fixed").arg(i));
            e.history(false);
            auto corner=at(from.hi)+QPointF(10,-10);
            drag(v,corner,corner+offset+at(axis(b)*16)-c);
            check((e.bounds().size()-from.size()-(axis(a)+axis(b))*16).length()<.02f,QString("2D %1 corner handle").arg(i));e.history(false);
            drag(v,c,c+offset);
            check((e.bounds().center()-axis(a)*16).length()<.02f,QString("2D %1 drag to move").arg(i));e.history(false);
            click(v,c);auto pivotState=e.handles;
            auto start=corner-c;drag(v,corner,c+QPointF(start.y(),-start.x()));
            check(pivotState==Handles::Turn&&std::abs(e.bounds().size()[a]-from.size()[b])<.05f&&std::abs(e.bounds().size()[b]-from.size()[a])<.05f,
                  QString("2D %1 rotate 90 degrees in active plane").arg(i));
            e.history(false);click(v,c);click(v,c);
            auto top=at(axis(b)*from.hi[b])-QPointF(0,10);drag(v,top,top+offset);
            check(e.handles==Handles::Shear&&std::abs(e.bounds().size()[a]-from.size()[a]-16)<.05f&&e.obj().faces.size()==6,
                  QString("2D %1 shear").arg(i));e.history(false);
        }
        reset();auto top=w.orth[0];auto center=top->mapPoint({});
        QPointF shift=top->mapPoint({16,0,0})-center;
        auto before=e.scene.doc.data();e.copy();drag(top,center,center+shift,Qt::ShiftModifier);
        check(e.scene.objs.size()==2&&e.selected.size()==1&&e.obj().center().x()==16&&e.clipboard.size()==1,"Shift drag creates one copy");
        e.history(false);check(before==e.scene.doc.data(),"Single undo after clone");
        event(top,QEvent::MouseButtonPress,center);event(top,QEvent::MouseMove,center+shift);
        bool preview=e.previewing;w.cancelGesture();event(top,QEvent::MouseButtonRelease,center+shift);
        check(preview&&!e.previewing&&before==e.scene.doc.data(),"Cancel leaves VMF untouched");
        drag(top,center,center+shift*.25,Qt::AltModifier);
        check(std::abs(e.bounds().center().x()-4)<.05,"Alt free drag");e.history(false);
        click(top,center,Qt::ControlModifier);check(!e.active(),"Ctrl toggles individual objects");
        reset();w.page(1);w.world->frame();pause(220);auto view=w.world;
        auto pt=view->mapPoint({});e.choose(-1);click(view,pt);check(e.active(),"3D select surface");
        auto up=view->handlePoint(SelectionDrag::Translate,2,1);drag(view,up,up-QPointF(0,52));
        check(e.active()&&e.bounds().center().z()>0&&e.bounds().center().x()==0,"3D arrow moves along Z");e.history(false);
        auto h=view->handlePoint(SelectionDrag::Stretch,2,1);drag(view,h,h-QPointF(0,48));
        check(e.bounds().hi.z()>48&&e.bounds().lo.z()==-48,"3D face handle resizes");e.history(false);
        click(view,pt);auto turn=view->handlePoint(SelectionDrag::Turn,2,1);
        auto relative=turn-pt;drag(view,turn,pt+QPointF(relative.y(),-relative.x()));
        check(e.handles==Handles::Turn&&std::abs(e.bounds().size().x()-64)<.1,"3D rotation handle");
        auto press=[&](QWidget *target,int k,int scan,Qt::KeyboardModifiers mods=Qt::NoModifier){
            QKeyEvent down(QEvent::KeyPress,k,mods,scan,0,0);QApplication::sendEvent(target,&down);
            QKeyEvent up(QEvent::KeyRelease,k,mods,scan,0,0);QApplication::sendEvent(target,&up);
        };
        press(view,0x423,0x12,Qt::ShiftModifier);
        bool ent=e.tool==Entity;press(view,0x42b,0x1f,Qt::ShiftModifier);
        check(ent&&e.tool==Select,"Russian layout Shift+E and Shift+S in 3D");
        press(view,0x427,0x2d);check(e.handles==Handles::Turn,"Russian layout X cycles selection handles");
        press(view,0x427,0x2d,Qt::ShiftModifier);
        check(w.stack->currentIndex()==0&&e.tool==Clip,"Shift+X switches to 2D clip");
        press(top,Qt::Key_S,0x1f,Qt::ShiftModifier);
        auto prev=e.bounds();press(top,Qt::Key_Right,0);
        check(e.tool==Select&&std::abs(e.bounds().center().x()-prev.center().x()-16)<.05f,"Selection shortcut and grid nudge");
        for(int step:{1,5,10}){
            w.grid->setCurrentText(QString::number(step));auto before=e.bounds().center();
            press(top,Qt::Key_Right,0);
            check(e.grid==step&&std::abs(e.bounds().center().x()-before.x()-step)<.01,QString("Move step %1").arg(step));
        }
        w.grid->setCurrentText("16");
        reset();center=top->mapPoint({});click(top,center);
        auto pivot=top->mapPoint({16,0,0});drag(top,center,pivot);
        check(e.customPivot&&(e.anchor()-V(16,0,0)).length()<.02,"Drag rotation pivot without changing geometry");
        reset();e.addBox({128,64,16},{192,128,64});e.choose(0,true);
        auto old=e.bounds();e.move({0,0,32},true);auto copied=e.bounds();
        check(e.selected.size()==2&&e.scene.objs.size()==4&&(copied.center()-old.center()-V(0,0,32)).length()<.01,"Group duplication preserves relative positions");
        e.load(emptyScene());e.scene.index();w.refresh(true);
    }
