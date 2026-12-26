// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
    QString modelBrowser(){
        Edit previewEdit;previewEdit.scene.resolver=resolverFor(db);previewEdit.lit=false;previewEdit.markers=false;
        QDialog dlg(this);Ui::ModelBrowser form;form.setupUi(&dlg);
        auto query=form.query;auto list=form.list;
        auto source=new QStringListModel(db->modelNames,&dlg);auto proxy=new QSortFilterProxyModel(&dlg);
        proxy->setSourceModel(source);proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);list->setModel(proxy);
        auto view=new World(previewEdit,db);form.viewportLayout->addWidget(view);form.split->setSizes({340,540});
        auto status=form.status;auto yaw=form.yaw,pitch=form.pitch;
        auto orbit=[&]{
            if(previewEdit.scene.objs.isEmpty())return;
            auto b=previewEdit.scene.objs.first().box;float y=yaw->value()*rad,p=pitch->value()*rad;
            V dir(cosf(y)*cosf(p),sinf(y)*cosf(p),sinf(p));
            view->camera(b.center()-dir*qMax(8.f,b.size().length()*1.15f),yaw->value(),pitch->value());
        };
        connect(yaw,&QSlider::valueChanged,&dlg,orbit);connect(pitch,&QSlider::valueChanged,&dlg,orbit);
        QString chosen;
        auto accept=bindButton(form.accept,"",[&]{if(!chosen.isEmpty())dlg.accept();});accept->setEnabled(false);
        auto show=[&](QString name){
            chosen.clear();accept->setEnabled(false);auto scene=emptyScene();scene.resolver=resolverFor(db);
            auto mdl=db->studio(name.toUtf8(),0,0);
            if(mdl){auto n=scene.entity("prop_static",{});n.set("model",name.toUtf8());scene.insert(n);chosen=name;accept->setEnabled(true);}
            scene.index();previewEdit.load(std::move(scene));view->dirty();orbit();
            status->setText(mdl?name+"   ·   "+display(str(mdl->box.size())):"Модель не найдена или отсутствует VVD/VTX");
        };
        connect(list->selectionModel(),&QItemSelectionModel::currentChanged,&dlg,[&](QModelIndex i){show(i.data().toString());});
        connect(list,&QListView::doubleClicked,&dlg,[&]{if(!chosen.isEmpty())dlg.accept();});
        connect(query,&QLineEdit::textChanged,&dlg,[&](QString q){
            proxy->setFilterFixedString(q.trimmed());if(proxy->rowCount())list->setCurrentIndex(proxy->index(0,0));else show(q.trimmed().toLower());
        });
        int at=db->modelNames.indexOf(e.active()?display(e.obj().model):"models/scp/map/bench.mdl");
        list->setCurrentIndex(proxy->index(qMax(0,at),0));query->setFocus();
        int result=dlg.exec();delete view;return result?chosen:QString();
    }
    void linkDialog(){
        if(e.selected.size()!=2){notice("С Ctrl выбери источник, затем получателя");return;}
        int to=e.current,from=-1;for(int i:e.selected)if(i!=to)from=i;
        if(from<0||to<0||e.scene.objs.at(from).child>=0||e.obj().child>=0){notice("Нужны две сущности");return;}
        QDialog dlg(this);dlg.resize(505,270);dlg.setWindowTitle("Соединить сущности");
        auto form=new QFormLayout(&dlg);
        auto desc=[&](int i){auto &o=e.scene.objs.at(i);return display(o.cls+" #"+o.id+" "+o.name);};
        auto title=new QLabel(desc(from)+" → "+desc(to));title->setTextFormat(Qt::PlainText);form->addRow(title);
        auto reverse=new QCheckBox("Поменять направление");form->addRow(reverse);
        auto output=suggest({"OnPressed","OnTrigger","OnStartTouch","OnEndTouch","OnOpen","OnClose"},"OnPressed");
        auto input=suggest({"Open","Close","Toggle","Enable","Disable","Trigger","TurnOn","TurnOff"},"Open");
        auto param=new QLineEdit;auto delay=new QDoubleSpinBox;delay->setRange(0,3600);
        auto once=new QCheckBox("Только один раз");form->addRow("Событие",output);form->addRow("Вход",input);
        form->addRow("Параметр",param);form->addRow("Задержка, с",delay);form->addRow(once);
        auto bar=new QHBoxLayout;form->addRow(bar);button(bar,"Отмена","","",[&]{dlg.reject();});
        button(bar,"Соединить","","",[&]{
            bool r=reverse->isChecked();
            if(!e.connectEntities(r?to:from,r?from:to,output->currentText().trimmed().toUtf8(),input->currentText().trimmed().toUtf8(),
                param->text().toUtf8(),delay->value(),once->isChecked())){QMessageBox::warning(&dlg,"Связь","Проверь поля. Запятые и кавычки недопустимы.");return;}
            dlg.accept();notice("Связь добавлена в выходы источника");
        });dlg.exec();
    }
