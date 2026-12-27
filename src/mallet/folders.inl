// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
QString mapsFolder;
    QFileSystemWatcher folderWatch;
    QTimer rescan;
    QString initialFolder()const{
        if(!mapsFolder.isEmpty())return mapsFolder;
        return path.isEmpty()?game+"/maps":QFileInfo(path).absolutePath();
    }
    void setMapsFolder(QString folder,bool remember=true){
        mapsFolder=QDir(folder).absolutePath();
        if(remember&&!testing){
            QSettings cfg(QSettings::IniFormat,QSettings::UserScope,"Mallet","Workspace");
            cfg.setValue("maps",mapsFolder);
        }
        tree();
    }
    void chooseFolder(){
        auto dir=QFileDialog::getExistingDirectory(this,"Папка карт и сценариев",initialFolder());
        if(!dir.isEmpty())setMapsFolder(dir);
    }
    void initFolder(){
        QSettings cfg(QSettings::IniFormat,QSettings::UserScope,"Mallet","Workspace");
        mapsFolder=cfg.value("maps").toString();
        rescan.setSingleShot(true);rescan.setInterval(350);
        connect(&folderWatch,&QFileSystemWatcher::directoryChanged,this,[this]{rescan.start();});
        connect(&rescan,&QTimer::timeout,this,[this]{tree();});
        tree();
    }
    // A standalone script must never replace the Lua attached to the open VMF.
    void editScript(QString file){
        QFile in(file);
        if(!in.open(QIODevice::ReadOnly)){error(in.errorString());return;}
        B original=in.readAll();in.close();
        QDialog dlg(this);dlg.resize(850,600);dlg.setWindowTitle(QDir::toNativeSeparators(file));
        auto box=::layout<QVBoxLayout>(&dlg,10,8);
        auto code=new LuaEdit;box->addWidget(code);code->setPlainText(display(original));code->document()->setModified(false);
        auto row=new QHBoxLayout;box->addLayout(row);
        auto status=new QLabel;status->setWordWrap(true);row->addWidget(status,1);
        auto saveScript=[&]{
            if(!code->document()->isModified())return true;
            if((!QFileInfo::exists(file)||readFile(file)!=original)&&QMessageBox::question(&dlg,"Lua","Файл изменился на диске. Перезаписать?",QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return false;
            B bytes=code->toPlainText().toUtf8();
            if(original.contains("\r\n"))bytes.replace("\n","\r\n");
            if(original.startsWith("\xef\xbb\xbf")&&!bytes.startsWith("\xef\xbb\xbf"))bytes.prepend("\xef\xbb\xbf");
            if(!saveFile(file,bytes)){status->setText("Не удалось сохранить файл");return false;}
            original=bytes;code->document()->setModified(false);status->setText("Сохранено");return true;
        };
        auto verify=button(row,"Проверить","lua","Ctrl+Enter",[&]{
            auto result=checkLua(game,code->toPlainText().toUtf8());status->setText(result.isEmpty()?"Ошибок нет":result);
        });
        verify->setShortcut(QKeySequence("Ctrl+Return"));
        button(row,"Сохранить","save","Ctrl+S",[&]{saveScript();})->setShortcut(QKeySequence::Save);
        button(row,"Закрыть","","",[&]{dlg.reject();});
        connect(code->document(),&QTextDocument::modificationChanged,&dlg,[&](bool on){if(on)status->clear();});
        do{
            code->setFocus();dlg.exec();
            if(!code->document()->isModified())break;
            auto choice=QMessageBox::question(this,"Lua","Сохранить изменения "+QFileInfo(file).fileName()+"?",QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel);
            if(choice==QMessageBox::Discard||(choice==QMessageBox::Save&&saveScript()))break;
        }while(true);
    }
    void openEntry(QString file){
        if(file.isEmpty())return;
        QFileInfo info(file);QString ext=info.suffix().toLower();
        if(ext=="bsp"){
            if(!QFileInfo::exists(baseOf(file)+".vmf")){
                notice("BSP — собранная карта. Для редактирования нужен исходник VMF.");
                QDesktopServices::openUrl(QUrl::fromLocalFile(info.absolutePath()));return;
            }
        }
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        bool client=file.endsWith(".client.lua",Qt::CaseInsensitive);
        int index=client?1:ext=="html"?2:ext=="css"?3:0;
        bool script=ext=="lua"||index;QString vmf=ext=="vmf"?file:(client?baseOf(baseOf(file)):baseOf(file))+".vmf";
        // ---> Chest-Software
        if(script&&!QFileInfo::exists(vmf)){editScript(file);return;}
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if(path.compare(vmf,Qt::CaseInsensitive)!=0)open(vmf,script?2:1,false,index);
        else {if(script)scripts->setCurrentIndex(index);page(script?2:1);}
        // ---> Chest-Software
    }
    void tree(){
        rescan.stop();
        QSet<QString> expanded;
        for(QTreeWidgetItemIterator it(files);*it;++it)if((*it)->isExpanded())expanded.insert((*it)->toolTip(0));
        int scroll=files->verticalScrollBar()->value();files->clear();
        QStringList dirs;
        auto add=[&](QTreeWidgetItem *parent,const QString &f,const QString &key,QColor color){
            auto item=new QTreeWidgetItem(parent,{QFileInfo(f).fileName()});
            item->setToolTip(0,QDir::toNativeSeparators(f));item->setIcon(0,glyph(key,color));
            if(key!="folder")item->setData(0,Qt::UserRole,f);
            if(!path.isEmpty()&&!f.compare(path,Qt::CaseInsensitive)){files->setCurrentItem(item);item->setForeground(0,mint);}
            return item;
        };
        std::function<void(QTreeWidgetItem *,const QString &)> scan=[&](QTreeWidgetItem *parent,const QString &dir){
            dirs<<dir;
            QDir d(dir);
            for(const auto &sub:d.entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks,QDir::Name|QDir::IgnoreCase)){
                auto item=add(parent,sub.absoluteFilePath(),"folder",amber);
                scan(item,sub.absoluteFilePath());
                if(!item->childCount()){delete item;continue;}
                item->setExpanded(expanded.contains(item->toolTip(0))||path.startsWith(sub.absoluteFilePath()+"/",Qt::CaseInsensitive));
            }
            QHash<QString,QTreeWidgetItem*> maps;
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            auto entries=d.entryInfoList({"*.vmf","*.lua","*.html","*.css","*.bsp"},QDir::Files|QDir::NoSymLinks,QDir::Name|QDir::IgnoreCase);
            // ---> Chest-Software
            for(auto &f:entries)if(f.suffix().toLower()=="vmf"){
                auto item=add(parent,f.absoluteFilePath(),"box",mint);
                maps.insert(f.completeBaseName().toLower(),item);
            }
            for(auto &f:entries){
                auto ext=f.suffix().toLower();if(ext=="vmf")continue;
                // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
                auto key=f.completeBaseName().toLower();if(ext=="lua"&&key.endsWith(".client"))key.chop(7);
                auto map=maps.value(key);
                // ---> Chest-Software
                add(map?map:parent,f.absoluteFilePath(),ext=="lua"?"lua":"build",ext=="lua"?QColor("#c4d7f0"):QColor("#909090"));
                if(map)map->setExpanded(true);
            }
        };
        QString rootDir=mapsFolder.isEmpty()?game+"/maps":mapsFolder;
        auto root=new QTreeWidgetItem(files,{QDir::toNativeSeparators(rootDir)});
        root->setToolTip(0,root->text(0));root->setIcon(0,glyph("folder",amber));
        if(QDir(rootDir).exists())scan(root,rootDir);
        if(!root->childCount())new QTreeWidgetItem(root,{dirs.isEmpty()?"Папка недоступна":"Нет карт и Lua"});
        root->setExpanded(true);files->verticalScrollBar()->setValue(scroll);
        auto old=folderWatch.directories();
        QSet<QString> wanted(dirs.begin(),dirs.end()),have(old.begin(),old.end());
        auto remove=(have-wanted).values(),insert=(wanted-have).values();
        if(!remove.isEmpty())folderWatch.removePaths(remove);
        if(!insert.isEmpty())folderWatch.addPaths(insert);
    }
