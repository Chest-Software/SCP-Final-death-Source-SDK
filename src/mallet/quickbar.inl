// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
    QHash<QString,QAction*> commandsUI;
    QMap<QString,QToolButton*> quickButtons;
    QFrame *quickBar=nullptr;
    QStackedWidget *viewControls=nullptr;
    QToolButton *uvButtons[4]{};
    QMenu *renderMenu=nullptr;
    void syncControls(){
        if(!quickBar||!viewControls)return;
        bool three=stack->currentIndex()==1,paint=three&&e.tool==Paint&&!world->walking;
        bool map=stack->currentIndex()<2;
        bool hasTabs=false;
        for(auto tab:tabs)hasTabs|=quickBar->isAncestorOf(tab);
        quickBar->setVisible(map||hasTabs);
        viewControls->setVisible(map);
        ui.quick_links->setVisible(three);
        ui.viewOptions->setVisible(three);
        viewControls->setCurrentIndex(three&&world->walking?2:paint?1:0);
        fitViewControls(viewControls->width());
        commandsUI["F12"]->setChecked(world->walking);
        quickButtons["uv"]->setChecked(paint);
        if(paint)uvButtons[world->mouseUV+1]->setChecked(true);
    }
    void fitQuickBar(){
        if(!quickBar)return;
        auto compact=[](QToolButton *b,bool small){
            b->setToolButtonStyle(small?Qt::ToolButtonIconOnly:Qt::ToolButtonTextBesideIcon);
        };
        for(auto tab:tabs)compact(tab,width()<1250);
        for(auto b:{ui.quick_restore,ui.quick_problems,ui.quick_preflight})compact(b,width()<1560);
        for(auto b:{ui.quick_magnet,ui.quick_multi,ui.quick_link,ui.quick_vertex,ui.quick_uv})
            compact(b,width()<1180);
    }
    void fitViewControls(int span){
        for(auto b:{lighting,marker,wire,ui.quick_links,ui.quick_layers,ui.quick_walk})
            b->setToolButtonStyle(span<900?Qt::ToolButtonIconOnly:Qt::ToolButtonTextBesideIcon);
        for(auto b:{models,helpers,toolsLayer})b->setVisible(span>=650&&stack->currentIndex()==1);
        docName->setVisible(span>=550||stack->currentIndex()!=1);
        for(auto b:uvButtons)b->setToolButtonStyle(span<490?Qt::ToolButtonIconOnly:Qt::ToolButtonTextBesideIcon);
    }
    void bindQuickTools(){
        quickBar=ui.quick;
        auto add=[&](QString key,QToolButton *b,QString icon,QString tip=QString()){
            auto a=commandsUI.value(key);Q_ASSERT(a);
            a->setIconText(" "+b->text());a->setIcon(glyph(icon));
            QString text=tip.isEmpty()?a->text():tip;
            if(!a->shortcut().isEmpty())text+="    "+a->shortcut().toString(QKeySequence::NativeText);
            a->setToolTip(text);
            b->setDefaultAction(a);b->setIconSize({17,17});b->setFocusPolicy(Qt::NoFocus);
            quickButtons[key]=b;
        };
        add("Ctrl+Shift+B",ui.quick_prefabs,"box");
        add("Shift+V",ui.quick_vertex,"vertex");
        add("Ctrl+Alt+V",ui.quick_layers,"layers");
        add("magnet",ui.quick_magnet,"magnet","Стыковать стены в пределах 4 единиц");
        auto multi=bindButton(ui.quick_multi,"multi",[this](bool on){
            if(on){shapeAction->setChecked(false);setTool(Select);}
            e.multiClick=on;
        });
        multi->setCheckable(true);multi->setFocusPolicy(Qt::NoFocus);quickButtons["multi"]=multi;
        add("Ctrl+Shift+K",ui.quick_link,"link","Выбери две сущности с помощью «Набор» и соедини их");
        add("links",ui.quick_links,"wire","Показать линии связей в 3D");
        auto uv=bindButton(ui.quick_uv,"paint",[this](bool on){
            page(1);setTool(on?Paint:Select);
        });
        uv->setCheckable(true);uv->setFocusPolicy(Qt::NoFocus);quickButtons["uv"]=uv;
        add("F12",ui.quick_walk,"walk");
        add("restore",ui.quick_restore,"restore","Восстановить карту и Lua из автосохранения");
        add("Alt+P",ui.quick_problems,"check");
        add("Shift+F9",ui.quick_preflight,"build","Проверить герметичность через VBSP без публикации");
        auto extra=ui.quick_extra;
        auto menu=new QMenu(extra);
        for(QString key:{"Ctrl+Shift+V","Ctrl+Alt+E","Ctrl+Alt+T","Ctrl+Shift+P","Ctrl+Shift+I","F6"})menu->addAction(commandsUI.value(key));
        menu->addSeparator();
        for(QString key:{"Alt+L","Alt+Left","Alt+Right","F8"})menu->addAction(commandsUI.value(key));
        auto viewMenu=new QMenu(ui.viewOptions);
        viewMenu->addMenu(renderMenu);viewMenu->addAction(commandsUI.value("gaps"));
        viewMenu->addSeparator();
        for(auto b:{lighting,marker,wire,models,helpers,toolsLayer}){
            auto a=viewMenu->addAction(b->text()==b->toolTip()?b->text():b->text()+" · "+b->toolTip());
            a->setCheckable(true);
            connect(viewMenu,&QMenu::aboutToShow,a,[a,b]{a->setChecked(b->isChecked());});
            connect(a,&QAction::triggered,b,&QToolButton::click);
        }
        ui.viewOptions->setMenu(viewMenu);ui.viewOptions->setPopupMode(QToolButton::InstantPopup);
        extra->setMenu(menu);extra->setPopupMode(QToolButton::InstantPopup);
        fitQuickBar();
        auto group=new QButtonGroup(ui.uvPanel);
        QStringList icons={"paint","move","rotate","scale"};
        int index=0;
        for(auto b:{ui.uv0,ui.uv1,ui.uv2,ui.uv3}){
            int i=index++;
            bindButton(b,icons[i],[this,i]{
                world->cancelGesture();world->mouseUV=i-1;world->setFocus();updateGuide();
            });
            b->setCheckable(true);group->addButton(b);uvButtons[i]=b;
        }
        bindButton(ui.uvFinish,"",[this]{setTool(Select);});
        auto key=[&](QToolButton *b,int k){
            b->setFocusPolicy(Qt::NoFocus);
            connect(b,&QToolButton::pressed,this,[this,k]{world->walkButton(k,true);});
            connect(b,&QToolButton::released,this,[this,k]{world->walkButton(k,false);});
        };
        key(ui.walkLeft,Qt::Key_A);key(ui.walkForward,Qt::Key_W);
        key(ui.walkBack,Qt::Key_S);key(ui.walkRight,Qt::Key_D);key(ui.walkJump,Qt::Key_Space);
        bindButton(ui.walkFinish,"",[this]{commandsUI.value("F12")->trigger();});
    }
