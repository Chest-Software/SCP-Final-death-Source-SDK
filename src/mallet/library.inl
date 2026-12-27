// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
    QString libraryRoot=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/Library";
    QString lastBackup;
    QTimer backupTimer;
    QString storage(QString sub)const{return libraryRoot+"/"+sub;}
    bool backup(){
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if(loading||(!e.dirty()&&!scriptsDirty()))return true;
        // ---> Chest-Software
        QString dir=storage("Recovery");if(!QDir().mkpath(dir))return false;
        QString key=QString::fromLatin1(QCryptographicHash::hash((path.isEmpty()?unsavedKey:path).toUtf8(),QCryptographicHash::Sha256).toHex().left(20));
        B contents;QDataStream stream(&contents,QIODevice::WriteOnly);stream.setVersion(QDataStream::Qt_6_0);
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        stream<<quint32(0x4d4c5431)<<path<<e.scene.doc.data()<<lua->toPlainText()<<hasLua<<clientLua->toPlainText()<<html->toPlainText()<<css->toPlainText();
        // ---> Chest-Software
        QString hash=QString::fromLatin1(QCryptographicHash::hash(contents,QCryptographicHash::Sha256).toHex());
        if(lastBackup==hash)return true;
        auto name=key+"-"+QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-zzz")+".recover";
        if(!saveFile(dir+"/"+name,contents))return false;
        lastBackup=hash;
        QDir folder(dir);auto entries=folder.entryList({key+"-*.recover"},QDir::Files,QDir::Time);
        for(int i=5;i<entries.size();i++)QFile::remove(folder.filePath(entries[i]));
        return true;
    }
    QString unsavedKey=QUuid::createUuid().toString();
    void resetBackup(){lastBackup.clear();unsavedKey=QUuid::createUuid().toString();}
    bool restoreBackup(QString file){
        QFile f(file);if(!f.open(QIODevice::ReadOnly))return false;
        QDataStream stream(&f);stream.setVersion(QDataStream::Qt_6_0);
        quint32 magic;QString original,script;B vmf;bool paired=false;
        stream>>magic;if(magic!=0x4d4c5431)return false;
        stream>>original>>vmf>>script>>paired;if(stream.status()!=QDataStream::Ok)return false;
        Scene s;s.resolver=resolverFor(db);
        try{s.doc=Parser(vmf).parse();s.ids(s.doc);s.index();}catch(const QString &){return false;}
        if(!canLeave())return true;
        resetBackup();path.clear();clearLeak();e.load(std::move(s));reference=e.scene;e.saved=-1;
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        loadUI();
        for(int i=1;i<pages.size()&&!stream.atEnd();++i){
            QString data;stream>>data;pages[i]->setPlainText(data);pages[i]->document()->setModified(!data.isEmpty());
        }
        // ---> Chest-Software
        hiddenAction->setChecked(false);hasLua=false;lua->setPlainText(script);lua->document()->setModified(paired||!script.isEmpty());
        scriptStatus->clear();needsFrame=true;refresh(true);tree();page(0);setTool(Select);world->spawn();
        notice("Восстановлена копия. Сохрани её под новым именем. "+original);return true;
    }
    void recoveryList(){
        QDir folder(storage("Recovery"));auto files=folder.entryInfoList({"*.recover"},QDir::Files,QDir::Time);
        if(files.isEmpty()){notice("Нет резервных копий");return;}
        QDialog dlg(this);dlg.resize(720,420);dlg.setWindowTitle("Восстановить как новую карту");
        auto l=::layout<QVBoxLayout>(&dlg,12,8);auto list=new QListWidget;l->addWidget(list);
        for(auto &info:files){
            QFile f(info.absoluteFilePath());if(!f.open(QIODevice::ReadOnly))continue;
            QDataStream in(&f);in.setVersion(QDataStream::Qt_6_0);quint32 magic;QString source;in>>magic;
            if(magic!=0x4d4c5431)continue;in>>source;
            auto item=new QListWidgetItem(info.lastModified().toString("dd.MM.yyyy  HH:mm:ss")+"    "+(source.isEmpty()?"Без имени":source),list);
            item->setData(Qt::UserRole,info.absoluteFilePath());
        }
        list->setCurrentRow(0);auto bar=new QHBoxLayout;l->addLayout(bar);
        button(bar,"Отмена","","",[&]{dlg.reject();});button(bar,"Восстановить","","",[&]{dlg.accept();});
        if(dlg.exec()&&list->currentItem()&&!restoreBackup(list->currentItem()->data(Qt::UserRole).toString()))error("Копия повреждена или недоступна");
    }
    void staircase(){
        if(loading)return;
        QDialog dlg(this);Ui::StairsDialog form;form.setupUi(&dlg);
        auto at=form.at;at->setText(display(str(snap(e.cursor,e.grid))));
        auto steps=form.steps,width=form.width,run=form.run,rise=form.rise;
        auto dir=form.dir;auto total=form.total;
        auto recalc=[=]{total->setText(QString("%1 × %2").arg(steps->value()*run->value()).arg(steps->value()*rise->value()));};
        for(auto b:{steps,run,rise})connect(b,&QSpinBox::valueChanged,&dlg,recalc);recalc();
        connect(form.cancel,&QToolButton::clicked,&dlg,&QDialog::reject);
        bindButton(form.confirm,"",[&]{
            V p;if(!coordinates(at->text(),p)||!e.stairs(p,steps->value(),width->value(),run->value(),rise->value(),dir->currentIndex())){
                QMessageBox::warning(&dlg,"Лестница","Проверь координаты и границы карты");return;}
            dlg.accept();setTool(Select);frame();
        });dlg.exec();
    }
    void starterPrefabs(QDir dir){
        if(!dir.entryList({"*.vmf"},QDir::Files).isEmpty())return;
        auto store=[&](QString name,const Scene &s){
            QFile f(dir.filePath(name+".vmf"));if(f.open(QIODevice::WriteOnly|QIODevice::NewOnly))f.write(s.doc.data());
        };
        auto room=emptyScene();
        auto block=[](Scene &s,V lo,V hi,B mat){s.insert(s.block(lo,hi,"scp/map/"+mat));};
        block(room,{0,0,0},{416,288,16},"concretefloor");block(room,{0,0,208},{416,288,224},"ceiling");
        for(float x:{0.f,400.f})block(room,{x,0,16},{x+16,288,208},"whitewall");
        for(float y:{0.f,272.f})block(room,{16,y,16},{400,y+16,208},"whitewall");
        room.insert(room.entity("light",{208,144,168}));store("Комната 384 × 256",room);
        auto stairs=emptyScene();for(int i=0;i<12;i++)block(stairs,{i*16.f,0,0},{(i+1)*16.f,96,(i+1)*8.f},"concretefloor");
        store("Лестница 12 ступеней",stairs);
        auto door=emptyScene();
        for(float x:{0.f,112.f})block(door,{x,0,0},{x+16,16,128},"metal");
        block(door,{16,0,112},{112,16,128},"metal");
        auto leaf=door.entity("func_door",{64,8,56});leaf.set("movedir","-90 0 0");leaf.set("speed","100");leaf.set("wait","4");
        leaf.set("spawnflags","1024");leaf.kids.append(door.block({16,4,0},{112,12,112},"scp/map/metalpanels"));door.insert(leaf);
        store("Подъёмная дверь с рамой",door);
        auto crate=emptyScene();block(crate,{0,0,0},{64,64,64},"metalpanels");
        for(float z:{0.f,56.f})block(crate,{0,-2,z},{64,0,z+8},"metal");
        store("Металлический ящик",crate);
    }
    QToolBar *pinBar=nullptr;
    QStringList pinnedFiles;
    QString pinSettings()const{return storage("prefabs.ini");}
    void initPrefabBar(){
        pinBar=new QToolBar(ui.pinnedPrefabs);
        pinBar->setMovable(false);pinBar->setFloatable(false);
        pinBar->setToolButtonStyle(Qt::ToolButtonTextOnly);
        pinBar->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        ui.pinnedLayout->addWidget(pinBar);
        QDir dir(storage("Prefabs"));
        if(!dir.mkpath("."))return;
        starterPrefabs(dir);
        QSettings cfg(pinSettings(),QSettings::IniFormat);
        QStringList defaults={"Комната 384 × 256.vmf","Лестница 12 ступеней.vmf","Подъёмная дверь с рамой.vmf"};
        const auto files=cfg.value("pinned",defaults).toStringList();
        for(const QString &file:files)
            if(QFileInfo(file).fileName()==file&&file.endsWith(".vmf",Qt::CaseInsensitive)
                &&dir.exists(file)&&!pinnedFiles.contains(file))pinnedFiles.append(file);
        refreshPins();
    }
    bool beginPrefab(const QString &file){
        if(loading)return false;
        auto src=std::make_shared<Scene>(Scene::load(QDir(storage("Prefabs")).filePath(file),resolverFor(db)));
        if(!src->error.isEmpty()||src->objs.isEmpty()){error("Не удалось открыть префаб: "+file);return false;}
        Box bounds;
        for(const auto &o:std::as_const(src->objs)){
            if(!o.box.valid()){error("Некорректные границы префаба: "+file);return false;}
            bounds.add(o.box.lo);bounds.add(o.box.hi);
        }
        if(stack->currentIndex()>1)page(0);
        shapeAction->setChecked(false);setTool(Select);
        e.prefabBounds=bounds;e.pendingPrefab=std::move(src);
        updateGuide();e.redraw();
        notice(QFileInfo(file).completeBaseName()+"    ЛКМ — поставить    Alt — без сетки    Esc / ПКМ — отменить");
        return true;
    }
    void refreshPins(){
        const auto old=pinBar->actions();
        pinBar->clear();
        for(auto a:old)a->deleteLater();
        for(const auto &file:std::as_const(pinnedFiles)){
            auto title=QFileInfo(file).completeBaseName();
            auto caption=pinBar->fontMetrics().elidedText(title,Qt::ElideRight,145);
            auto a=pinBar->addAction(caption.replace("&","&&"));
            a->setToolTip(title+" · Выбрать место на карте");
            connect(a,&QAction::triggered,this,[this,file]{beginPrefab(file);});
        }
    }
    void prefabs(){
        if(loading)return;
        QDir dir(storage("Prefabs"));if(!dir.mkpath(".")){error("Не удалось открыть папку префабов");return;}
        starterPrefabs(dir);
        QDialog dlg(this);dlg.setWindowTitle("Библиотека префабов");dlg.resize(620,440);
        auto l=::layout<QVBoxLayout>(&dlg,14,9);auto list=new QListWidget;l->addWidget(list);
        l->addWidget(new QLabel("Отметь префабы, чтобы закрепить их на нижней панели."));
        auto reload=[&]{
            QSignalBlocker block(list);list->clear();
            const auto files=dir.entryList({"*.vmf"},QDir::Files,QDir::Name);
            for(const auto &file:files){
                auto item=new QListWidgetItem(file,list);
                item->setCheckState(pinnedFiles.contains(file)?Qt::Checked:Qt::Unchecked);
            }
            list->setCurrentRow(0);
        };
        reload();
        connect(list,&QListWidget::itemChanged,&dlg,[this](QListWidgetItem *item){
            auto file=item->text();
            pinnedFiles.removeAll(file);
            if(item->checkState()==Qt::Checked)pinnedFiles.append(file);
            QSettings cfg(pinSettings(),QSettings::IniFormat);
            cfg.setValue("pinned",pinnedFiles);cfg.sync();
            if(cfg.status()!=QSettings::NoError)notice("Не удалось сохранить закреплённые префабы");
            refreshPins();
        });
        auto bar=new QHBoxLayout;l->addLayout(bar);
        button(bar,"Сохранить выделение","","",[&]{
            QString file=QFileDialog::getSaveFileName(&dlg,"Префаб",dir.filePath("prefab.vmf"),"Префаб (*.vmf)");
            if(file.isEmpty())return;if(!file.endsWith(".vmf",Qt::CaseInsensitive))file+=".vmf";
            if(QFileInfo(file).absoluteDir()!=dir||QFileInfo(file).isSymLink()||QFileInfo(file)==QFileInfo(path)){error("Сохрани новый префаб в папке библиотеки");return;}
            if(!saveFile(file,e.prefabData())){error("Не удалось сохранить префаб");return;}reload();
            auto found=list->findItems(QFileInfo(file).fileName(),Qt::MatchExactly);if(!found.isEmpty())list->setCurrentItem(found.first());
        })->setEnabled(e.active());
        button(bar,"Папка","folder","",[&]{QDesktopServices::openUrl(QUrl::fromLocalFile(dir.absolutePath()));});
        auto insert=[&]{
            if(list->currentItem()&&beginPrefab(list->currentItem()->text()))dlg.accept();
        };
        connect(list,&QListWidget::itemDoubleClicked,&dlg,insert);button(bar,"Разместить…","","Выбрать место на карте",insert);dlg.exec();
    }
    void layers(){
        if(loading)return;
        QDialog dlg(this);dlg.setWindowTitle("VisGroups · слои карты");dlg.resize(660,440);
        auto l=::layout<QVBoxLayout>(&dlg,12,9);auto tree=new QTreeWidget;l->addWidget(tree);
        tree->setHeaderLabels({"Слой","Виден","Заблокирован","Объектов"});tree->setColumnWidth(0,245);tree->setColumnWidth(1,80);tree->setColumnWidth(2,145);
        auto fill=[&](auto &self,const Node &parent,QTreeWidgetItem *root)->void{
            for(auto &layer:parent.kids)if(layer.kind=="visgroup"){
                auto item=new QTreeWidgetItem(root);B id=layer.get("visgroupid");
                item->setData(0,Qt::UserRole,id);item->setText(0,display(layer.get("name")));
                item->setCheckState(1,layer.get("mallet_hidden")=="1"?Qt::Unchecked:Qt::Checked);
                item->setCheckState(2,layer.get("mallet_locked")=="1"?Qt::Checked:Qt::Unchecked);
                self(self,layer,item);
            }
        };
        auto counts=[&]{
            QHash<B,int> count;
            for(auto &o:std::as_const(e.scene.objs))for(auto &p:o.node(std::as_const(e.scene.doc)).find("editor").kv)
                if(p.key=="visgroupid")count[p.val]++;
            for(QTreeWidgetItemIterator it(tree);*it;++it)(*it)->setText(3,QString::number(count.value((*it)->data(0,Qt::UserRole).toByteArray())));
        };
        auto load=[&]{tree->clear();fill(fill,e.scene.doc.find("visgroups"),tree->invisibleRootItem());counts();tree->expandAll();};load();
        auto id=[&]{return tree->currentItem()?tree->currentItem()->data(0,Qt::UserRole).toByteArray():B();};
        connect(tree,&QTreeWidget::itemChanged,&dlg,[&](QTreeWidgetItem *r,int col){
            if(col!=1&&col!=2)return;
            auto key=r->data(0,Qt::UserRole).toByteArray();
            e.commit([&]{
                auto update=[&](auto &self,Node &parent)->void{
                    for(auto &n:parent.kids)if(n.kind=="visgroup"){
                        if(n.get("visgroupid")==key)n.set(col==1?"mallet_hidden":"mallet_locked",(r->checkState(col)==Qt::Checked)==(col==2)?"1":"0");
                        self(self,n);
                    }
                };update(update,e.scene.doc.child("visgroups"));
            });
        });
        auto bar=new QHBoxLayout;l->addLayout(bar);
        button(bar,"Новый слой","","Создать слой из выделения",[&]{
            auto name=QInputDialog::getText(&dlg,"Новый слой","Название").trimmed();
            if(name.isEmpty()||name.contains('"'))return;
            int number=1;for(QTreeWidgetItemIterator it(tree);*it;++it)number=qMax(number,(*it)->data(0,Qt::UserRole).toInt()+1);
            B key=B::number(number);
            e.commit([&]{
                e.scene.doc.child("visgroups").kids.append(Node{"visgroup",{{"name",name.toUtf8()},{"visgroupid",key},{"color","96 180 220"}}});
                for(int i:std::as_const(e.selected))e.scene.objs.at(i).node(e.scene.doc).child("editor").kv.append(Pair{"visgroupid",key});
            });
            QSignalBlocker block(tree);load();tree->setCurrentItem(tree->topLevelItem(tree->topLevelItemCount()-1));
        });
        for(bool add:{true,false})button(bar,add?"Добавить выделение":"Исключить выделение","","",[&,add]{if(!id().isEmpty()){e.assignLayer(id(),add);counts();}});
        button(bar,"Выбрать слой","","",[&]{
            auto key=id();if(key.isEmpty())return;
            e.selected.clear();e.face=e.current=-1;e.resetHandles();
            for(int i=0;i<e.scene.objs.size();i++)if(e.editable(i))
                for(auto &p:e.scene.objs.at(i).node(std::as_const(e.scene.doc)).find("editor").kv)
                    if(p.key=="visgroupid"&&p.val==key){e.selected.insert(i);e.current=i;}
            e.changed(false);dlg.accept();if(e.active())frame();
        });dlg.exec();
    }
