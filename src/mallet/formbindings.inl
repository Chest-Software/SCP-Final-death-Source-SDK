// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
    template<class F> QToolButton *bindButton(QToolButton *b,QString icon,F fn){
        if(!icon.isEmpty())b->setIcon(glyph(icon));
        b->setCursor(Qt::PointingHandCursor);
        connect(b,&QToolButton::clicked,this,fn);
        return b;
    }
    void bindForm(){
        stack=ui.stack;files=ui.files;objects=ui.objects;grid=ui.grid;
        depth=ui.depth;wallHeight=ui.wallHeight;wallThickness=ui.wallThickness;log=ui.log;
        props=ui.props;io=ui.io;details=ui.details;selection=ui.selection;
        tex=ui.tex;docName=ui.docName;toolName=ui.toolName;hint=ui.centralWidget->findChild<QLabel*>("hint");
        scriptStatus=ui.scriptStatus;transformPanel=ui.transformPanel;colPanel=ui.colPanel;toolStrip=ui.toolStrip;
        inspector=ui.inspector;wallFields=ui.wallFields;blockFields=ui.blockFields;colSwatch=ui.colSwatch;
        pickTexture=ui.pickTexture;groupButton=ui.groupButton;ungroupButton=ui.ungroupButton;run=ui.run;
        buildBtn=ui.buildBtn;viewControls=ui.viewControls;lighting=ui.lighting;models=ui.models;
        wire=ui.wire;marker=ui.marker;helpers=ui.helpers;toolsLayer=ui.toolsLayer;
        ui.logo->setPixmap(glyph("logo").pixmap(29,29));
        bindButton(ui.openFile,"folder",[this]{openDialog();});
        bindButton(ui.saveFile,"save",[this]{save();});
        bindButton(ui.undo,"undo",[this]{history(false);});
        bindButton(ui.redo,"redo",[this]{history(true);});
        bindButton(groupButton,"group",[this]{e.group();});
        bindButton(ungroupButton,"ungroup",[this]{e.ungroup();});
        groupButton->setEnabled(false);ungroupButton->setEnabled(false);groupLabels();
        const QStringList icons{"grid","box","lua","run"};
        int pageIndex=0;
        for(auto b:{ui.tab0,ui.tab1,ui.tab2,ui.tab3}){
            int i=pageIndex++;
            tabs[i]=bindButton(b,icons[i],[this,i]{page(i);});
        }
        bindButton(ui.optionsButton,"",[this]{compilerSettings(true);});
        bindButton(buildBtn,"build",[this]{compile(false);});
        bindButton(run,"",[this]{compile(true);});run->setIcon(glyph("run",QColor("#1b1b1b")));
        bindQuickTools();
        initPrefabBar();
        bindButton(ui.chooseFolder,"folder",[this]{chooseFolder();});
        bindButton(ui.refreshFiles,"",[this]{tree();});
        bindButton(ui.newMap,"",[this]{newMap();});
        files->setHeaderHidden(true);
        connect(files,&QTreeWidget::itemDoubleClicked,this,[this](QTreeWidgetItem *i,int){
            openEntry(i->data(0,Qt::UserRole).toString());
        });
        filter->setSourceModel(names);filter->setFilterCaseSensitivity(Qt::CaseInsensitive);objects->setModel(filter);
        objects->setEditTriggers(QListView::NoEditTriggers);objects->setUniformItemSizes(true);
        connect(ui.search,&QLineEdit::textChanged,filter,&QSortFilterProxyModel::setFilterFixedString);
        connect(objects,&QListView::clicked,this,[this](const QModelIndex &i){e.choose(filter->mapToSource(i).row(),e.multiClick||(QApplication::keyboardModifiers()&Qt::ControlModifier));});
        connect(objects,&QListView::doubleClicked,this,[this]{frame();});
        ui.sidebar->setSizes({275,480});
        docName->setMinimumWidth(75);docName->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        auto toggle=[&](QToolButton *b,QString key,bool &val){
            bindButton(b,key,[this,&val](bool on){val=on;world->update();for(auto v:orth)v->dirty();});
            b->setChecked(val);
        };
        toggle(lighting,"light",e.lit);toggle(marker,"entity",e.markers);toggle(wire,"box",e.wire);
        toggle(models,"",e.showModels);toggle(helpers,"",e.showHelpers);toggle(toolsLayer,"",e.showTools);
        bindButton(ui.focus,"target",[this]{frame();});
        viewControls->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        ui.xyLayout->addWidget(orth[0]);ui.xzLayout->addWidget(orth[1]);ui.yzLayout->addWidget(orth[2]);
        ui.plan->setSizes({560,375});
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        ui.perspectiveLayout->addWidget(world);setupScripts();ui.gameClientLayout->addWidget(live);
        // ---> Chest-Software
        bindButton(ui.validate,"lua",[this]{validate();});
        bindButton(ui.insertXYZ,"",[this]{
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            V v=e.active()?e.selectionPosition():e.cursor;editor()->insertPlainText("Vector("+display(str(v)).replace(" ",", ")+")");editor()->setFocus();
            // ---> Chest-Software
        });
        bindButton(ui.insertEvent,"",[this]{
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            editor()->insertPlainText("\nhook.add(\"Think\", \"map.event\", function()\n    -- Обработчик события\n    hook.remove(\"Think\", \"map.event\")\nend)\n");editor()->setFocus();
            // ---> Chest-Software
        });
        log->setFont(QFont("Consolas",9));log->hide();

        ui.workspace->setStretchFactor(1,1);ui.workspace->setSizes({219,975,285});
        QStringList toolIcons{"select","wall","entity","light","paint","clip","pan","box"};
        int toolIndex=0;
        for(auto b:{ui.toolSelect,ui.toolWall,ui.toolEntity,ui.toolLight,ui.toolPaint,ui.toolClip,ui.toolPan,ui.toolBlock}){
            int i=toolIndex++;
            tools[i]=bindButton(b,toolIcons[i],[this,i]{setTool(Tool(i));});
            toolNames[i]=b->text();
            b->setToolTip(toolNames[i]+"    "+toolKeys[i]+"\n"+guides[i]+(i==Select?"\nПовторный щелчок или X меняет режим":""));
            b->setIconSize(QSize(21,21));
        }
        if(hint)hint->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        grid->setCurrentText(QString::number(e.grid));
        connect(grid,&QComboBox::currentTextChanged,this,[this](QString s){e.grid=s.toInt();for(auto v:orth)v->dirty();});
        auto dimension=[&](QSpinBox *field,int &value){
            field->setValue(value);
            connect(field,&QSpinBox::valueChanged,this,[&value](int v){value=v;});
        };
        dimension(wallThickness,e.wallThickness);dimension(wallHeight,e.wallHeight);dimension(depth,e.depth);
        selection->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        QLineEdit *fields[2][3]={{ui.posX,ui.posY,ui.posZ},{ui.dimX,ui.dimY,ui.dimZ}};
        for(int row=0;row<2;++row){
            for(int k=0;k<3;k++){
                auto v=fields[row][k];
                auto validator=new QDoubleValidator(row?.01:-65536,65536,4,v);validator->setLocale(QLocale::c());v->setValidator(validator);
                (row?dims:xyz)[k]=v;
                connect(v,&QLineEdit::editingFinished,this,[this,v,row,k]{
                    if(!e.active()||!v->isModified())return;
                    v->setModified(false);bool ok;float value=v->text().toFloat(&ok);if(!ok)return;
                    Box box=e.bounds();if(row){if(value<=0)return;box.hi[k]=box.lo[k]+value;e.resize(box);}
                    else e.move(axis(k)*(value-e.selectionPosition()[k]));
                });
            }
        }
        bindButton(colSwatch,"",[this]{pickColor();});
        auto bindPage=[&](QTableWidget *view,QToolButton *add,QToolButton *remove){
            configureTable(view);
            bindButton(add,"",[this,view]{addPair(view);});
            bindButton(remove,"",[this,view]{removePair(view);});
            connect(view,&QTableWidget::cellChanged,this,[this,view](int r,int c){
                if(!e.active()||c!=1||r<0)return;
                B v=view->item(r,c)->text().toUtf8();if(v.contains('"')){refresh(false);return;}
                auto faceIndex=view->item(r,0)->data(Qt::UserRole);
                if(view==props&&faceIndex.isValid()){
                    B key=view->item(r,0)->text().toUtf8();
                    e.commit([&]{
                        int j=faceIndex.toInt();
                        auto &side=e.obj().side(e.scene.doc,j);side.set(key,v);
                        if(!e.style.sourceId.isEmpty()&&side.get("id")==e.style.sourceId){
                            e.material=side.get("material");e.style.read(side,e.obj().faces.at(j).normal);
                        }
                    });
                }else if(view==props)e.property(view->item(r,0)->text().toUtf8(),v);
                else e.commit([&]{e.obj().node(e.scene.doc).child("connections").kv[r].val=v;});
            });
        };
        bindPage(props,ui.propsAdd,ui.propsRemove);bindPage(io,ui.ioAdd,ui.ioRemove);
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        connect(ui.lightKind,&QComboBox::currentIndexChanged,this,[this](int index){
            e.lightClass=index==1?"light":"light_dynamic";
            updateGuide();
        });
        // ---> Chest-Software
        entity=suggest(classes(),"info_target",ui.entity);
        connect(entity,&QComboBox::currentTextChanged,this,[this](QString s){if(!s.isEmpty()&&!s.contains('"'))e.classname=s.toUtf8();});
        bindButton(ui.pickModel,"box",[this]{
            auto model=modelBrowser();if(model.isEmpty())return;
            if(!db->studio(model.toUtf8(),0,0)){error("Модель не найдена или нет файлов VVD/VTX");return;}
            e.propModel=model.toUtf8();
            if(e.active()&&e.obj().model.endsWith(".mdl")&&QMessageBox::question(this,"Модель","Заменить модель выбранного объекта? Если нет, включится размещение.")==QMessageBox::Yes){
                e.property("model",e.propModel);
            }else{
                if(!e.classname.startsWith("prop_"))entity->setCurrentText("prop_static");
                setTool(Entity);setHint("Установить  "+model);if(stack->currentIndex()==1)world->setFocus();
            }
        });
        material=suggest(db->names,display(e.material),ui.material);
        connect(material,&QComboBox::currentTextChanged,this,[this](QString s){
            if(!s.isEmpty()&&!s.contains('"')){e.style={};e.material=s.toLower().toUtf8();preview();}
        });
        tex->setScaledContents(true);
        bindButton(pickTexture,"grid",[this]{browse();});
        bindButton(ui.applyTexture,"paint",[this]{e.texture(e.material);});
        preview();
    }
