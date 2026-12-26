// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
BakePasses passes;
    QString currentStage;
    struct Options{
        QString folder,exe;
        int vis=0,light=0,bounces=2,threads=0,scale=0;
        bool split=true;
    } options,job;
    struct BuildStep{
        QString kind,program,args;
        bool enabled=true;
    };
    struct Profile{
        QString name;
        QList<BuildStep> steps;
    };
    QList<Profile> profiles;
    int profileIndex=0;
    bool expert=false;
    QList<BuildStep> commands;
    bool ranVBSP=false,ranVRAD=false,ranVVIS=false;
    Profile basicProfile(QString title,int vis,int light,int bounce){
        return {title,{
            {"vbsp","vbsp.exe","-game $game $vmf"},
            {"vvis","vvis.exe",vis?"-game $game $bsp":"-game $game -fast $bsp"},
            {"vrad","vrad.exe",QString("-game $game %1 -bounce %2 $bsp").arg(light==1?"-ldr":light==2?"-hdr":"-both").arg(bounce)}
        }};
    }
    void readProfiles(QSettings &cfg){
        profiles.clear();
        for(auto v:cfg.value("profiles").toList()){
            auto m=v.toMap();Profile p{m.value("name").toString()};
            for(auto entry:m.value("steps").toList()){
                auto item=entry.toMap();
                p.steps.append(BuildStep{item["kind"].toString(),item["program"].toString(),item["args"].toString(),item["on"].toBool()});
            }
            if(!p.name.isEmpty()&&!p.steps.isEmpty())profiles.append(p);
        }
        if(profiles.isEmpty()){
            profiles.append(basicProfile("Стандартная",0,0,2));
            profiles.append(basicProfile("Финальная",1,0,8));
            profiles.append(basicProfile("Геометрия без света",0,0,0));
            profiles.last().steps[2].enabled=false;
            profiles.append(basicProfile("Только освещение",0,0,2));
            profiles.last().steps[0].enabled=profiles.last().steps[1].enabled=false;
        }
        profileIndex=qBound(0,cfg.value("profile",0).toInt(),int(profiles.size()-1));
        expert=cfg.value("expert",false).toBool();
    }
    static void storeProfiles(QSettings &cfg,const QList<Profile> &list,int index,bool useExpert){
        QVariantList data;
        for(auto &profile:list){
            QVariantList steps;
            for(auto &s:profile.steps)steps.append(QVariantMap{{"kind",s.kind},{"program",s.program},{"args",s.args},{"on",s.enabled}});
            data.append(QVariantMap{{"name",profile.name},{"steps",steps}});
        }
        cfg.setValue("profiles",data);cfg.setValue("profile",index);cfg.setValue("expert",useExpert);
    }
    QString defaultTools()const{
        const QString dir=bin+"/maptools/bin/x64";
        for(const auto *file:{"vbsp.exe","vvis.exe","vrad.exe","vvis_dll.dll","vrad_dll.dll","materialsystem.dll","vbsp.32768.sha256"})
            if(!QFileInfo(dir+"/"+file).isFile())return bin;
        return dir;
    }
    QString programPath(const BuildStep &s,QString dir)const{
        if(dir.isEmpty())dir=s.kind=="tool"?bin:defaultTools();
        return QDir::cleanPath(QDir(dir).absoluteFilePath(QDir::fromNativeSeparators(s.program.trimmed())));
    }
    static QStringList expandArgs(QString input,const QMap<QString,QString> &vars){
        // Split before substitution so filenames with spaces remain single arguments.
        QStringList result=QProcess::splitCommand(input);
        static const QRegularExpression token(R"(\$[a-zA-Z_]+)");
        for(auto &arg:result){
            QString expanded;int pos=0;auto it=token.globalMatch(arg);
            while(it.hasNext()){
                auto m=it.next();expanded+=arg.mid(pos,m.capturedStart()-pos)+vars.value(m.captured(),m.captured());pos=m.capturedEnd();
            }
            arg=expanded+arg.mid(pos);
        }
        return result;
    }
    QString checkSteps(const Profile &profile,QString folder)const{
        int order=-1;
        for(const auto &s:profile.steps)if(s.enabled){
            if(s.kind!="tool"){
                int stage=QStringList{"vbsp","vvis","vrad"}.indexOf(s.kind);
                if(stage<=order)return "Порядок основных этапов — VBSP, VVIS, VRAD. Каждый можно отключить.";
                order=stage;
            }
            if(s.program.trimmed().isEmpty()||!QFileInfo(programPath(s,folder)).isFile())
                return "Проверь путь к программе   "+programPath(s,folder);
            if(s.args.count('"')%2)return "Незакрытые кавычки в параметрах "+s.program;
        }
        return order<0?"Включи хотя бы один этап компиляции":QString();
    }
    void compilerSettings(bool show){
        QSettings cfg(QSettings::IniFormat,QSettings::UserScope,"Mallet","Compiler");
        options.exe=cfg.value("gameExe").toString();
        options.folder=cfg.value("bin").toString();
        options.vis=qBound(0,cfg.value("vis",0).toInt(),1);
        options.light=qBound(0,cfg.value("light",0).toInt(),2);
        options.bounces=qBound(0,cfg.value("bounces",2).toInt(),100);
        options.threads=qBound(0,cfg.value("threads",0).toInt(),64);
        options.scale=qBound(0,cfg.value("scale",0).toInt(),3);
        options.split=cfg.value("split",true).toBool();
        readProfiles(cfg);
        if(!show)return;
        QDialog dlg(this);Ui::CompilerDialog form;form.setupUi(&dlg);
        auto folder=form.folder;folder->setText(options.folder);folder->setPlaceholderText(QDir::toNativeSeparators(defaultTools()));
        bindButton(form.folderBrowse,"",[&]{
            auto chosen=QFileDialog::getExistingDirectory(&dlg,"Папка компиляторов",folder->text().isEmpty()?bin:folder->text());
            if(!chosen.isEmpty())folder->setText(chosen);
        });
        auto exe=form.exe;exe->setText(options.exe);
        auto detected=autoExe(gameRoot());
        exe->setPlaceholderText(detected.isEmpty()?"Автопоиск в "+QDir::toNativeSeparators(gameRoot()):QDir::toNativeSeparators(detected));
        bindButton(form.exeBrowse,"",[&]{
            auto f=QFileDialog::getOpenFileName(&dlg,"Игра",gameRoot(),"Игры (*.exe)");
            if(!f.isEmpty())exe->setText(f);
        });
        form.game->setText(QDir::toNativeSeparators(game));
        auto split=form.split;split->setChecked(options.split);
        auto scale=form.scale;scale->setCurrentIndex(options.scale);
        auto threads=form.threads;threads->setValue(options.threads);
        auto tabs=form.tabs;tabs->setCurrentIndex(expert?1:0);
        auto vis=form.vis;vis->setCurrentIndex(options.vis);
        auto light=form.light;light->setCurrentIndex(options.light);
        auto bounce=form.bounce;bounce->setValue(options.bounces);
        auto list=profiles;auto names=form.names;auto steps=form.steps;
        auto program=form.program,args=form.args,preview=form.preview;
        auto browse=bindButton(form.browse,"",[&]{
            auto f=QFileDialog::getOpenFileName(&dlg,"Программа",folder->text().isEmpty()?bin:folder->text(),"Программы (*.exe)");
            if(!f.isEmpty())program->setText(f);
        });
        for(auto b:{form.var_game,form.var_vmf,form.var_bsp,form.var_path,form.var_file,form.var_source}){
            QString var="$"+b->objectName().mid(4);
            bindButton(b,"",[args,var]{args->insert(var);args->setFocus();});
        }
        auto selected=[&]()->BuildStep*{
            int i=names->currentIndex(),j=steps->currentRow();
            return i>=0&&i<list.size()&&j>=0&&j<list[i].steps.size()?&list[i].steps[j]:nullptr;
        };
        auto refreshStep=[&]{
            auto s=selected();program->setEnabled(s);args->setEnabled(s);browse->setEnabled(s);
            QSignalBlocker p(program),a(args);
            program->setText(s?s->program:"");args->setText(s?s->args:"");
            preview->setText(s?s->program+" "+s->args:"");preview->setCursorPosition(0);
        };
        auto populate=[&](int row){
            QSignalBlocker block(steps);steps->clear();
            if(names->currentIndex()>=0)for(auto &s:list[names->currentIndex()].steps){
                auto item=new QListWidgetItem(s.kind=="tool"?QFileInfo(s.program).fileName():s.kind.toUpper(),steps);
                item->setCheckState(s.enabled?Qt::Checked:Qt::Unchecked);
            }
            steps->setCurrentRow(qBound(0,row,steps->count()-1));refreshStep();
        };
        auto reload=[&](int index){
            QSignalBlocker b(names);names->clear();for(auto &p:list)names->addItem(p.name);
            names->setCurrentIndex(index);populate(0);
        };
        connect(names,&QComboBox::currentIndexChanged,&dlg,[&]{populate(0);});
        connect(steps,&QListWidget::currentRowChanged,&dlg,[&]{refreshStep();});
        connect(steps,&QListWidget::itemChanged,&dlg,[&](QListWidgetItem *item){
            list[names->currentIndex()].steps[steps->row(item)].enabled=item->checkState()==Qt::Checked;
        });
        auto edited=[&]{
            if(auto s=selected()){
                s->program=program->text();s->args=args->text();preview->setText(s->program+" "+s->args);preview->setCursorPosition(0);
                if(s->kind=="tool")steps->currentItem()->setText(QFileInfo(s->program).fileName());
            }
        };
        connect(program,&QLineEdit::textChanged,&dlg,edited);connect(args,&QLineEdit::textChanged,&dlg,edited);
        bindButton(form.copyProfile,"",[&]{
            bool ok;auto name=QInputDialog::getText(&dlg,"Новый профиль","Название",QLineEdit::Normal,names->currentText()+" — копия",&ok).trimmed();
            if(!ok||name.isEmpty())return;
            if(names->findText(name)>=0){QMessageBox::warning(&dlg,"Mallet","Профиль уже существует");return;}
            auto copy=list.at(names->currentIndex());copy.name=name;list.append(copy);reload(list.size()-1);
        });
        bindButton(form.deleteProfile,"",[&]{
            if(list.size()==1)return;
            if(QMessageBox::question(&dlg,"Mallet","Удалить профиль «"+names->currentText()+"»?")==QMessageBox::Yes){list.removeAt(names->currentIndex());reload(0);}
        });
        bindButton(form.addStep,"",[&]{
            auto f=QFileDialog::getOpenFileName(&dlg,"Дополнительный этап",bin,"Программы (*.exe)");if(f.isEmpty())return;
            auto &seq=list[names->currentIndex()].steps;seq.append(BuildStep{"tool",f,"$bsp"});populate(seq.size()-1);
        });
        for(int d:{-1,1})bindButton(d<0?form.up:form.down,"",[&,d]{
            int r=steps->currentRow();if(r<0||r+d<0||r+d>=steps->count())return;
            list[names->currentIndex()].steps.move(r,r+d);populate(r+d);
        });
        bindButton(form.removeStep,"",[&]{
            auto s=selected();if(!s)return;int r=steps->currentRow();
            if(s->kind=="tool")list[names->currentIndex()].steps.removeAt(r);else s->enabled=false;
            populate(r);
        });
        reload(profileIndex);
        auto saveOptions=[&](bool start){
            QString dir=QDir::fromNativeSeparators(folder->text().trimmed());
            bool advanced=tabs->currentIndex()==1;
            auto p=advanced?list[names->currentIndex()]:basicProfile("",vis->currentIndex(),light->currentIndex(),bounce->value());
            auto issue=checkSteps(p,dir);if(!issue.isEmpty()){QMessageBox::warning(&dlg,"Mallet",issue);return;}
            auto file=QDir::fromNativeSeparators(exe->text().trimmed());
            if(!file.isEmpty()&&!validExe(file)){
                QMessageBox::warning(&dlg,"Mallet","Укажи полный путь к существующему EXE или очисти поле для автопоиска.");return;
            }
            cfg.setValue("gameExe",file);
            cfg.setValue("bin",dir);cfg.setValue("split",split->isChecked());cfg.setValue("scale",scale->currentIndex());
            cfg.setValue("vis",vis->currentIndex());cfg.setValue("light",light->currentIndex());
            cfg.setValue("bounces",bounce->value());cfg.setValue("threads",threads->value());
            storeProfiles(cfg,list,names->currentIndex(),advanced);cfg.sync();dlg.done(start?2:1);
        };
        bindButton(form.cancel,"",[&]{dlg.reject();});
        bindButton(form.save,"",[&]{saveOptions(false);});
        bindButton(form.build,"build",[&]{saveOptions(true);})->setEnabled(!busy&&!loading);
        int result=dlg.exec();
        if(result){compilerSettings(false);if(result==2)compile(false);}
    }
