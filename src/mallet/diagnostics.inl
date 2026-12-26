// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
    QList<LeakSite> sites;
    int siteIndex=0,buildSerial=0;
    bool checking=false;
    void goSite(int index,bool perspective){
        if(sites.isEmpty()){notice("Сначала загрузи линию утечки или проверь карту");return;}
        siteIndex=(index+sites.size())%sites.size();
        const auto &s=sites.at(siteIndex);
        cancelGesture();setTool(Select);
        if(s.object>=0){
            e.choose(s.object,false,s.face,true);
            if(e.editable(s.other)){e.selected.insert(s.other);e.changed(false);}
        }else e.choose(-1);
        for(auto view:orth){view->gapA=s.a;view->gapB=s.b;view->gapAt=s.at;}
        world->gapCaption=QString("%1 / %2    ").arg(siteIndex+1).arg(sites.size())+s.text;
        world->gapA=s.a;world->gapB=s.b;world->gapAt=s.at;
        V d=s.dir.isNull()?axis(0):s.dir;
        world->camera(s.at+d*72,atan2f(-d.y(),-d.x())/rad,asinf(qBound(-1.f,d.z(),1.f))/rad);
        centerViews(s.at);
        if(s.other>=0)for(auto view:orth)view->zoomLeak(s.score);
        page(perspective?1:0);
        notice(QString("Место %1 из %2   ·   ").arg(siteIndex+1).arg(sites.size())+s.text);
    }
    void reportMap(bool entities){
        if(loading||busy)return;
        QDialog dlg(this);dlg.resize(850,520);dlg.setWindowTitle(entities?"Отчёт по сущностям":"Проверка карты");
        auto layout=::layout<QVBoxLayout>(&dlg,14,9);
        auto search=new QLineEdit;search->setPlaceholderText("Фильтр по ID, классу, имени или описанию");layout->addWidget(search);
        auto list=new QTreeWidget;list->setRootIsDecorated(false);
        list->setHeaderLabels({"ID","Класс",entities?"Имя и модель":"Результат проверки"});
        list->setColumnWidth(0,85);list->setColumnWidth(1,175);layout->addWidget(list,1);
        auto add=[&](int i,int face,QString text,bool bad){
            auto row=new QTreeWidgetItem(list);
            if(i>=0){auto &o=e.scene.objs.at(i);row->setText(0,display(o.id));row->setText(1,display(o.cls));}
            row->setText(2,text);row->setToolTip(2,text);
            row->setData(0,Qt::UserRole,i);row->setData(1,Qt::UserRole,face);
            if(bad)row->setForeground(2,QColor("#ff8585"));
        };
        if(entities){
            for(int i=0;i<e.scene.objs.size();i++){
                auto &o=e.scene.objs.at(i);
                if(o.child<0)add(i,-1,display(o.name+"   "+o.model),false);
            }
            list->setSortingEnabled(true);
        }else{
            for(auto &issue:inspectMap(e.scene,*db))add(issue.object,issue.face,issue.text,issue.error);
            auto luaError=checkLua(game,lua->toPlainText().toUtf8());
            if(!luaError.isEmpty())add(-1,-1,luaError,true);
            if(!list->topLevelItemCount())add(-1,-1,"Локальных ошибок нет. Проверь герметичность через VBSP.",false);
        }
        connect(search,&QLineEdit::textChanged,&dlg,[=](QString q){
            for(int i=0;i<list->topLevelItemCount();i++){
                auto r=list->topLevelItem(i);r->setHidden(!(r->text(0)+" "+r->text(1)+" "+r->text(2)).contains(q,Qt::CaseInsensitive));
            }
        });
        auto bar=new QHBoxLayout;layout->addLayout(bar);
        auto jump=[&]{
            auto r=list->currentItem();if(!r||r->isHidden())return;
            int id=r->data(0,Qt::UserRole).toInt();if(id<0)return;
            dlg.accept();page(0);setTool(Select);e.choose(id,false,r->data(1,Qt::UserRole).toInt(),true);frame();world->frame();
        };
        connect(list,&QTreeWidget::itemDoubleClicked,&dlg,[&]{jump();});
        button(bar,"К объекту","","",jump);bar->addStretch();
        if(!entities)button(bar,"Проверить через VBSP","build","Без публикации BSP",[&]{dlg.done(2);});
        button(bar,"Закрыть","","",[&]{dlg.reject();});
        if(dlg.exec()==2)compile(false,true);
    }
    void replaceMaterial(){
        if(loading||busy)return;
        QDialog dlg(this);dlg.setWindowTitle("Замена материалов");dlg.resize(550,180);
        auto form=new QFormLayout(&dlg);
        QString current=material->currentText();
        if(e.active()&&!e.obj().faces.isEmpty())current=display(e.obj().faces.at(qBound(0,e.face,int(e.obj().faces.size()-1))).mat);
        auto from=suggest(db->names,current),to=suggest(db->names,material->currentText());
        form->addRow("Найти",from);form->addRow("Заменить на",to);
        auto only=new QCheckBox("Только в выделении");only->setChecked(e.active());only->setEnabled(e.active());form->addRow(only);
        auto bar=new QHBoxLayout;form->addRow(bar);
        button(bar,"Отмена","","",[&]{dlg.reject();});
        button(bar,"Заменить","","",[&]{dlg.accept();});
        if(!dlg.exec())return;
        auto norm=[](QString s){return s.trimmed().toUtf8().replace('\\','/').toLower();};
        auto a=norm(from->currentText()),b=norm(to->currentText());
        if(b.isEmpty()||a==b||b.contains('"')||b.contains('\n')||b.contains('\r'))return;
        QList<QPair<int,int>> matches;
        for(int i=0;i<e.scene.objs.size();i++){
            auto &o=e.scene.objs.at(i);if(!e.editable(i)||o.hidden||(only->isChecked()&&!e.selected.contains(i)))continue;
            for(int j=0;j<o.faces.size();j++)if(o.faces.at(j).mat==a)matches.append({i,j});
        }
        if(!matches.isEmpty())e.commit([&]{for(auto [i,j]:matches)e.scene.objs.at(i).side(e.scene.doc,j).set("material",b);});
        notice(QString("Заменено граней: %1").arg(matches.size()));
    }
