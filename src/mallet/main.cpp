// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "world.h"
#include "icons.h"
#include "theme.h"
#include "luaedit.h"
#include "gameview.h"
#include "incremental.h"
#include <optional>
#include "diagnostics.h"
#include "ui_CompilerDialog.h"
#include "ui_MainWindow.h"
#include "ui_MaterialBrowser.h"
#include "ui_ModelBrowser.h"
#include "ui_OpeningDialog.h"
#include "ui_StairsDialog.h"

static QString appDir(){return QCoreApplication::applicationDirPath();}
static QString baseOf(QString path){QFileInfo f(path);return f.absolutePath()+"/"+f.completeBaseName();}
static QString gameRoot(){return QDir::cleanPath(appDir()+"/..");}
static QString autoExe(const QString &root){
    for(QString name:{"scpfd_win64.exe","hl2.exe"}){
        QFileInfo f(QDir(root),name);
        if(f.isFile())return f.absoluteFilePath();
    }
    return {};
}
static bool validExe(const QString &path){
    QFileInfo f(path);
    return f.isAbsolute()&&f.isFile()&&f.suffix().compare("exe",Qt::CaseInsensitive)==0;
}
static QString findGame(){
    QString game=qEnvironmentVariable("MALLET_GAME");
    if(game.isEmpty())game=QString::fromUtf8(readFile(appDir()+"/game.txt")).trimmed();
    if(game.isEmpty()){
        QSettings cfg(QSettings::IniFormat,QSettings::UserScope,"Mallet","Compiler");
        QString exe=cfg.value("gameExe").toString();
        QStringList roots;
        if(validExe(exe))roots<<QFileInfo(exe).absolutePath();
        roots<<gameRoot()<<QDir::cleanPath(gameRoot()+"/../../scpfd");
        for(const auto &root:roots)for(QString mod:{"scp","hl2"})
            if(QFileInfo(root+"/"+mod+"/gameinfo.txt").isFile())return root+"/"+mod;
        game=gameRoot()+"/scp";
    }
    return QDir::cleanPath(QDir::fromNativeSeparators(game));
}
static void configureTable(QTableWidget *w){
    w->verticalHeader()->hide();w->verticalHeader()->setDefaultSectionSize(26);
    w->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);w->setAlternatingRowColors(true);
    w->setSelectionMode(QAbstractItemView::SingleSelection);w->setWordWrap(false);
}
static QComboBox *suggest(QStringList choices,QString value,QComboBox *w=nullptr){
    if(!w)w=new QComboBox;
    w->setEditable(true);w->setMaxVisibleItems(16);w->setInsertPolicy(QComboBox::NoInsert);w->addItems(choices);
    w->setCurrentText(value);w->completer()->setFilterMode(Qt::MatchContains);
    w->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);w->setMinimumContentsLength(5);
    return w;
}
class Window:public QMainWindow{
public:
    Ui::MainWindow ui;
    QString game=findGame(),bin=QFileInfo(game).absolutePath()+"/bin";
    std::shared_ptr<Materials> db=std::make_shared<Materials>(game);
    EditorIcons editorIcons{db};
    Edit e;
    QString path;
    QStackedWidget *stack;
    World *world=new World(e,db);
    GameView *live=new GameView;
    Ortho *orth[3]={new Ortho(e,0,1,"Сверху   XY"),new Ortho(e,0,2,"Спереди   XZ"),new Ortho(e,1,2,"Справа   YZ")};
    LuaEdit *lua=new LuaEdit;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    #include "mapui.inl"
    // ---> Chest-Software
    QTreeWidget *files;
    QListView *objects;
    QStringListModel *names=new QStringListModel(this);
    QSortFilterProxyModel *filter=new QSortFilterProxyModel(this);
    QComboBox *grid,*material,*entity;
    QSpinBox *depth,*wallHeight,*wallThickness;
    QWidget *wallFields,*blockFields;
    QToolButton *groupButton=nullptr,*ungroupButton=nullptr;
    QAction *copyAction,*pasteAction,*duplicateAction,*eraseAction,*rotateAction,*tieAction,*untieAction,*hollowAction,*groupAction,*ungroupAction,*selectGroupAction;
    QToolButton *tools[ToolCount],*tabs[4],*marker,*lighting,*models,*helpers,*toolsLayer,*wire,*run,*buildBtn;
    QPlainTextEdit *log;
    QTableWidget *props,*io;
    QTabWidget *details;
    QLineEdit *xyz[3],*dims[3];
    QLabel *selection,*counts=label("","dim"),*coords=label("","dim"),*tex,*docName,*toolName,*hint,*scriptStatus;
    QWidget *transformPanel,*colPanel,*toolStrip,*inspector;
    QToolButton *colSwatch,*pickTexture;
    QAction *hiddenAction=nullptr,*shapeAction=nullptr,*openingAction=nullptr;
    bool loading=false,busy=false,hasLua=false,needsFrame=true,testing=false;
    QStringList toolNames={"Выбор","Стена","Сущность","Свет","Материал","Разрез","Камера","Браш"};
    QStringList toolKeys={"Shift+S","Shift+B","Shift+E","Shift+L","Shift+T","Shift+X","Shift+C","Shift+R"};
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    QStringList guides={"ЛКМ  выбрать    ·    Ctrl  добавить    ·    ПКМ  меню","Тяни ЛКМ вдоль стены    ·    Alt  без сетки","Клик по сетке или поверхности","Выбери тип света и кликни по поверхности","ЛКМ  взять образец    ·    ПКМ  нанести    ·    Shift + ПКМ  весь объект","Выбери браш и проведи линию в 2D","ЛКМ  обзор в 3D    ·    СКМ  сдвиг","Тяни ЛКМ от угла до угла    ·    ПКМ  Make Hollow"};
    // ---> Chest-Software
    QProcess proc;std::unique_ptr<QTemporaryDir> stage;
    QString buildBase,stageBase;bool launching=false;
    QStringList classes(){
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        QStringList list{"info_target","info_player_start","info_player_deathmatch","npc_scp_infected_classd","npc_scp_infected_staff","npc_scp049","light_dynamic","light","light_spot","logic_scp_power"};
        // ---> Chest-Software
        QRegularExpression rx(R"(@PointClass[^\r\n]*?=\s*(\w+))",QRegularExpression::CaseInsensitiveOption);
        for(QString name:{"base","halflife2","hl2mp"}){
            QString text=QString::fromLocal8Bit(readFile(bin+"/"+name+".fgd"));auto matches=rx.globalMatch(text);
            while(matches.hasNext())list.append(matches.next().captured(1));
        }
        list+=QDir(game+"/lua/entities").entryList(QDir::Dirs|QDir::NoDotAndDotDot);
        list.removeDuplicates();return list;
    }
    template<class F>QToolButton *button(QBoxLayout *l,QString text,QString icon,QString tip,F fn){
        auto b=btn(text,icon,tip);l->addWidget(b);connect(b,&QToolButton::clicked,this,fn);return b;
    }
    template<class F>QAction *action(QMenu *m,QString s,QString shortcut,F fn){
        auto a=m->addAction(s);if(!shortcut.isEmpty())a->setShortcut(QKeySequence(shortcut));
        if(!shortcut.isEmpty())commandsUI.insert(shortcut,a);
        connect(a,&QAction::triggered,this,fn);return a;
    }
    #include "quickbar.inl"
    #include "library.inl"
    #include "browser.inl"
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    QStringList lampNames={"Исходные настройки","Лаборатория","Тяжёлая зона","Авария","Отключение питания"};
    void lightSetup(){
        QDialog dlg(this);dlg.setWindowTitle("Свет и электросеть");QFormLayout form(&dlg);
        QComboBox preset;preset.addItems(lampNames);preset.setCurrentIndex(e.lampPreset);
        QCheckBox automatic("Подбирать радиус и яркость по комнате");automatic.setChecked(e.lampAuto);
        QComboBox groups;groups.setEditable(true);groups.addItem("");
        QList<int> lamps;
    // ---> Chest-Software
        for(int i=0;i<e.scene.objs.size();++i){
            const auto &o=e.scene.objs.at(i);
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            if(o.cls!="light_dynamic")continue;
            auto g=display(o.node(std::as_const(e.scene.doc)).get("powergroup"));
            if(!g.isEmpty()&&groups.findText(g)<0)groups.addItem(g);
            if(e.selected.contains(i)&&e.editable(i))lamps.append(i);
        }
        groups.setCurrentText(display(e.lampGroup));
        QCheckBox selection(QString("Изменить выбранные light_dynamic (%1)").arg(lamps.size()));
        selection.setEnabled(!lamps.isEmpty());
        QCheckBox assign("Назначить группу выбранным лампам");
        assign.setEnabled(false);connect(&selection,&QCheckBox::toggled,&assign,&QWidget::setEnabled);
        QSpinBox length;length.setRange(0,192);length.setSingleStep(8);length.setSuffix(" ед.");
        length.setValue(e.lampLength<0?(e.lampPreset==1?56:0):e.lampLength);
        connect(&preset,&QComboBox::currentIndexChanged,&length,[&](int i){length.setValue(i==1?56:0);});
        QCheckBox area("Задать длину вручную");area.setChecked(e.lampLength>=0);
        length.setEnabled(area.isChecked());connect(&area,&QCheckBox::toggled,&length,&QWidget::setEnabled);
        QLabel tip("Авария и отключение питания — резервные лампы. Они включаются при аварии. Длина действует на точечные источники без конуса. Угол задаёт направление.");
        tip.setWordWrap(true);tip.setMinimumWidth(420);
        form.addRow("Профиль", &preset);form.addRow(&automatic);
        form.addRow("Группа питания",&groups);form.addRow(&area,&length);form.addRow(&tip);form.addRow(&selection);form.addRow(&assign);
            // ---> Chest-Software
        QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        buttons.button(QDialogButtonBox::Ok)->setText("Применить");
        connect(&buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
        connect(&buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);form.addRow(&buttons);
        if(!dlg.exec())return;
        auto g=groups.currentText().trimmed();
        if(!QRegularExpression("^[A-Za-z0-9_-]{0,32}$").match(g).hasMatch()||g.compare("all",Qt::CaseInsensitive)==0){
            error("Группа допускает до 32 латинских букв, цифры, дефис и подчёркивание. Имя all зарезервировано.");return;
        }
        e.lampPreset=preset.currentIndex();e.lampGroup=g.toLatin1();e.lampAuto=automatic.isChecked();
        e.lampLength=area.isChecked()?length.value():-1;
        if(selection.isChecked())e.commit([&]{
            for(int i:lamps){auto &o=e.scene.objs[i];e.configureLamp(o.node(e.scene.doc),o.position(),e.lampPreset,e.lampAuto,e.lampGroup,assign.isChecked());}
        });
        ui.lightKind->setCurrentIndex(0);setTool(Light);
    }
    void lampReport(){
        QStringList report;int checked=0;
        QList<int> lights;
        // ---> Chest-Software
        for(int i=0;i<e.scene.objs.size();++i){
            const auto &o=e.scene.objs.at(i);
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            if(!o.light||o.hidden||o.cls=="env_projectedtexture")continue;
            const auto &n=o.node(std::as_const(e.scene.doc));
            if(n.get("powerbackup")=="1"||n.get("StartDisabled")=="1")continue;
            lights.append(i);
        }
        for(int i:lights){
            // ---> Chest-Software
            const auto &o=e.scene.objs.at(i);
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            if(!e.selected.isEmpty()&&!e.selected.contains(i))continue;
            if(checked==256){report<<"Достигнут лимит 256 ламп. Выдели нужный участок.";break;}
            ++checked;
            const auto &n=o.node(std::as_const(e.scene.doc));bool dyn=o.cls=="light_dynamic";
            auto m=e.measureRoom(o.position());
            float r=n.get(dyn?"distance":"_zero_percent_distance").toFloat();
            float power=dyn?n.get("brightness").toFloat():numbers(n.get("_light"))[3]/60.f;
            QStringList warnings;
            if(m.walls<4)warnings<<"открытое пространство, оценка неточна";
            if((r>0&&r<m.drop)||power<m.exponent-1||(dyn&&r<=0))warnings<<"риск недосвета";
            if(power>m.exponent+1||m.drop<12)warnings<<"риск пересвета";
            int overlap=0;
            for(int j:lights)if(j!=i&&(e.scene.objs.at(j).position()-o.position()).lengthSquared()<.09f*m.radius*m.radius)++overlap;
            if(overlap>=2)warnings<<"перекрытие ламп, возможен пересвет";
            if(!warnings.isEmpty())report<<QString("#%1   %2   ·   радиус ~%3, яркость ~%4").arg(display(o.id),warnings.join(", ")).arg(m.radius).arg(dyn?m.exponent:60*m.exponent);
        }
        if(lights.isEmpty())report<<"Нет основных ламп. Возможен недосвет.";
        else if(!checked)report<<"Выдели основные лампы или сними выделение для проверки карты.";
        else if(report.isEmpty())report<<"Явных проблем по размерам комнат нет.";
        log->clear();log->appendPlainText(QString("Проверено ламп — %1. Оценка по геометрии до VRAD, без резервных ламп.").arg(checked));
        log->appendPlainText(report.join("\n"));log->show();
    }
    void previewLights(){
        if(live->active()){page(3);return;}
        if(busy||path.isEmpty()){notice("Сначала собери карту через F9.");return;}
        QString name=QFileInfo(path).completeBaseName(),exe=options.exe.isEmpty()?autoExe(gameRoot()):options.exe;
        if(!QRegularExpression("^[a-zA-Z0-9_][a-zA-Z0-9_-]{0,62}$").match(name).hasMatch()||!validExe(exe)||
           !QFileInfo::exists(game+"/maps/"+name+".bsp")){
            notice("Нет установленного BSP или EXE. Собери и опубликуй карту через F5.");return;
        }
        if((e.dirty()||QFileInfo(path).lastModified()>QFileInfo(game+"/maps/"+name+".bsp").lastModified())&&
            QMessageBox::question(this,"Предпросмотр DX11","Есть изменения. Показать последнюю установленную сборку без них?")!=QMessageBox::Yes)return;
        page(3);if(!live->launch(game,name,exe,false,true)){page(1);error("Не удалось открыть предпросмотр.");}
    }
            // ---> Chest-Software
    void menus(){
        auto f=menuBar()->addMenu("Файл");
        action(f,"Новая карта","Ctrl+N",[this]{newMap();});
        action(f,"Выбрать папку карт…","Ctrl+Alt+O",[this]{chooseFolder();});
        action(f,"Обновить список файлов","Ctrl+R",[this]{tree();});
        action(f,"Открыть карту или Lua…","Ctrl+O",[this]{openDialog();});
        commandsUI["restore"]=action(f,"Восстановить автосохранение…","",[this]{recoveryList();});
        action(f,"Сохранить","Ctrl+S",[this]{save();});
        action(f,"Сохранить как…","Ctrl+Shift+S",[this]{save(true);});
        action(f,"Показать в проводнике","",[this]{QDesktopServices::openUrl(QUrl::fromLocalFile(path.isEmpty()?initialFolder():QFileInfo(path).absolutePath()));});
        f->addSeparator();action(f,"Выйти","Alt+F4",[this]{close();});
        auto edit=menuBar()->addMenu("Правка");
        action(edit,"Отменить","Ctrl+Z",[this]{history(false);});
        action(edit,"Повторить","Ctrl+Y",[this]{history(true);});
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        copyAction=action(edit,"Копировать","Ctrl+C",[this]{if(inCode())editor()->copy();else e.copy();});
        pasteAction=action(edit,"Вставить","Ctrl+V",[this]{if(inCode())editor()->paste();else e.paste();});
        // ---> Chest-Software
        action(edit,"Специальная вставка…","Ctrl+Shift+V",[this]{
            if(inCode()||loading||stack->currentIndex()>1)return;
            if(e.clipboard.isEmpty()){notice("Сначала скопируй объекты через Ctrl+C");return;}
            QDialog dlg(this);dlg.setWindowTitle("Специальная вставка");
            auto form=new QFormLayout(&dlg);
            auto count=new QSpinBox;count->setRange(1,256);form->addRow("Число копий",count);
            QSpinBox *step[3];
            for(int i=0;i<3;i++){
                step[i]=new QSpinBox;step[i]->setRange(-32768,32768);step[i]->setValue(i?0:e.grid);
                form->addRow("Шаг "+QString("XYZ").mid(i,1),step[i]);
            }
            auto angle=new QDoubleSpinBox;angle->setRange(-360,360);form->addRow("Поворот Z за шаг, °",angle);
            auto bar=new QHBoxLayout;form->addRow(bar);
            button(bar,"Отмена","","",[&]{dlg.reject();});button(bar,"Вставить","","",[&]{dlg.accept();});
            if(dlg.exec())e.pasteSeries(count->value(),V(step[0]->value(),step[1]->value(),step[2]->value()),angle->value());
        });
        duplicateAction=action(edit,"Дублировать","Ctrl+D",[this]{if(e.active()&&!inCode()){e.copy();e.paste();}});
        eraseAction=action(edit,"Удалить","Delete",[this]{if(!inCode())e.erase();});
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        action(edit,"Выбрать все","Ctrl+A",[this]{if(inCode())editor()->selectAll();else{for(int i=0;i<e.scene.objs.size();i++)if(e.editable(i))e.selected.insert(i);e.current=e.selected.isEmpty()?-1:*e.selected.begin();e.face=-1;e.resetHandles();e.changed(false);}});
        // ---> Chest-Software
        action(edit,"Отмена действия или выбора","Esc",[this]{if(stack->currentIndex()<2&&!cancelGesture()){e.choose(-1);setTool(Select);}});
        auto v=menuBar()->addMenu("Вид");
        action(v,"Три проекции","F2",[this]{page(0);});
        action(v,"Перспектива","F3",[this]{page(1);});
        action(v,"Сценарий Lua","F4",[this]{page(2);});
        action(v,"Прогулка с коллизиями","F12",[this]{
            if(loading){syncControls();return;}
            bool start=!world->walking;quickButtons["multi"]->setChecked(false);e.multiClick=false;page(1);shapeAction->setChecked(false);setTool(Select);world->setWalking(start);syncControls();
        });
        commandsUI["F12"]->setCheckable(true);
        auto wires=action(v,"Связи сущностей","",[this]{world->showLinks=!world->showLinks;world->update();});
        commandsUI["links"]=wires;wires->setCheckable(true);wires->setChecked(true);
        auto render=v->addMenu("Освещение 3D");renderMenu=render;
        auto visual=[&](QString text,bool &flag,QString key){
            QSettings cfg("Mallet","Viewport");
            flag=cfg.value(key,true).toBool();
            auto a=render->addAction(text);a->setCheckable(true);a->setChecked(flag);
            connect(a,&QAction::toggled,this,[this,&flag,key](bool on){flag=on;QSettings("Mallet","Viewport").setValue(key,on);world->update();});
        };
        visual("Тени от приоритетной лампы",world->castShadows,"shadows");
        visual("Затемнение углов (SSAO)",world->occlusion,"ao");
        visual("Материалы PBR",world->pbr,"pbr");
        world->exposure=qBound(.1f,QSettings("Mallet","Viewport").value("exposure",.82).toFloat(),3.f);
        action(render,"Экспозиция…","",[this]{
            bool ok;auto v=QInputDialog::getDouble(this,"Экспозиция 3D","Яркость (по умолчанию 0,82)",world->exposure,.1,3,2,&ok);
            if(ok){world->exposure=v;QSettings("Mallet","Viewport").setValue("exposure",v);world->update();}
        });
        auto gaps=action(v,"Показывать зазоры до 4 ед.","",[this]{world->gapWarnings=!world->gapWarnings;world->update();});
        commandsUI["gaps"]=gaps;gaps->setCheckable(true);gaps->setChecked(true);
        action(v,"Фокус на выделении","F",[this]{frame();});
        action(v,"Показать всю карту","Home",[this]{frame(true);});
        action(v,"Тест в редакторе","F7",[this]{page(3);});
        action(v,"К точке игрока","F6",[this]{page(1);world->spawn();});
        action(v,"Панели","Tab",[this]{bool on=!inspector->isVisible();ui.sidebar->setVisible(on);inspector->setVisible(on);});
        auto hidden=action(v,"Показать скрытые объекты Hammer","Ctrl+H",[this]{
            if(loading||e.scene.doc.index("world")<0)return;
            Scene old=e.scene;e.scene.showHidden=!e.scene.showHidden;
            e.scene.index(&old);e.selected.clear();e.current=e.face=-1;
            refresh(true);notice(e.scene.showHidden?"Включены блоки hidden. В BSP они остаются скрытыми.":"Скрытые объекты отключены");
        });hidden->setCheckable(true);hiddenAction=hidden;
        auto map=menuBar()->addMenu("Карта");
        groupAction=action(map,"Сгруппировать","Ctrl+G",[this]{e.group();});
        selectGroupAction=action(map,"Выбрать всю группу","Ctrl+Alt+G",[this]{e.selectGroup();});
        ungroupAction=action(map,"Разгруппировать","Ctrl+Shift+G",[this]{e.ungroup();});
        action(map,"Библиотека префабов…","Ctrl+Shift+B",[this]{prefabs();});
        action(map,"Создать лестницу…","Ctrl+Alt+S",[this]{staircase();});
        action(map,"VisGroups · слои…","Ctrl+Alt+V",[this]{layers();});
        action(map,"Соединить сущности…","Ctrl+Shift+K",[this]{linkDialog();});
        auto magnet=action(map,"Стыковка стен","",[this]{e.magnet=!e.magnet;});
        commandsUI["magnet"]=magnet;magnet->setCheckable(true);magnet->setChecked(e.magnet);
        shapeAction=action(map,"Вершины и грани в 3D","Shift+V",[this]{
            bool enabled=shapeAction->isChecked();page(1);setTool(Select);
            world->vertexMode=enabled;world->update();
        });
        shapeAction->setCheckable(true);
        openingAction=action(map,"Дверной или оконный проём…","Ctrl+Shift+D",[this]{openingDialog();});
        commandsUI["room"]=action(map,"Создать комнату из браша…","",[this]{
            if(!e.canHollow()||!SolidOps::rect(e.obj())){notice("Выдели один прямоугольный браш мира");return;}
            bool ok;int t=QInputDialog::getInt(this,"Комната","Толщина стен внутрь",16,1,1024,1,&ok);
            if(ok)e.makeHollow(t);
        });
        hollowAction=action(map,"Make Hollow…","Ctrl+Shift+H",[this]{hollowDialog();});
        rotateAction=action(map,"Повернуть на угол…","Ctrl+M",[this]{bool ok;double a=QInputDialog::getDouble(this,"Вращение Z","Угол в градусах",90,-360,360,2,&ok);if(ok)e.rotate(a);});
        tieAction=action(map,"Связать с сущностью…","Ctrl+T",[this]{
            bool ok;auto cls=QInputDialog::getItem(this,"Браш-сущность","Класс",{"func_detail","func_door","func_brush","trigger_once","trigger_multiple","func_button"},0,true,&ok);
            if(ok&&!cls.isEmpty()&&!cls.contains('"'))e.tie(cls.toUtf8());
        });
        untieAction=action(map,"Вернуть браши в мир","Ctrl+Shift+W",[this]{e.untie();});
        action(map,"Текстуры…","Shift+A",[this]{browse();});
        action(map,"Меньше шаг","[",[this]{grid->setCurrentIndex(qMax(0,grid->currentIndex()-1));});
        action(map,"Больше шаг","]",[this]{grid->setCurrentIndex(qMin(grid->count()-1,grid->currentIndex()+1));});
        action(map,"Перейти к координатам…","Ctrl+Shift+P",[this]{
            bool ok=false;auto at=world->eye();
            auto s=QInputDialog::getText(this,"Перейти к координатам","X Y Z",QLineEdit::Normal,
                QString("%1 %2 %3").arg(at.x()).arg(at.y()).arg(at.z()),&ok);
            if(!ok)return;
            if(!coordinates(s,at)){error("Введи три числа через пробел");return;}
            cancelGesture();world->moveEye(at);centerViews(at);
            if(stack->currentIndex()!=1)page(0);
        });
        action(map,"Найти браш или грань по ID…","Ctrl+Shift+I",[this]{
            if(loading)return;
            bool ok=false;
            auto id=B::number(QInputDialog::getInt(this,"Поиск по ID","ID браша или грани",1,1,2147483647,1,&ok));
            if(!ok)return;
            const auto &doc=std::as_const(e.scene.doc);
            for(int i=0;i<e.scene.objs.size();i++){
                auto &o=e.scene.objs.at(i);int face=-1;
                if(o.id!=id){
                    for(int j=0;j<o.faces.size();j++){
                        int parent=o.faces.at(j).parent;
                        if(o.side(doc,j).get("id")==id||(parent>=0&&o.node(doc).kids.at(parent).get("id")==id)){face=j;break;}
                    }
                    if(face<0)continue;
                }
                page(0);setTool(Select);e.choose(i,false,face,true);frame();world->frame();return;
            }
            notice("ID не найден среди видимых объектов");
        });
        action(map,"Проверить карту…","Alt+P",[this]{reportMap(false);});
        action(map,"Отчёт по сущностям…","Ctrl+Alt+E",[this]{reportMap(true);});
        action(map,"Заменить материал…","Ctrl+Alt+T",[this]{replaceMaterial();});
        action(map,"Место утечки в 3D","Alt+L",[this]{goSite(siteIndex,true);});
        action(map,"Следующее место утечки","Alt+Right",[this]{goSite(siteIndex+1,stack->currentIndex()==1);});
        action(map,"Предыдущее место утечки","Alt+Left",[this]{goSite(siteIndex-1,stack->currentIndex()==1);});
        action(map,"Загрузить линию утечки…","",[this]{
            auto file=QFileDialog::getOpenFileName(this,"Линия утечки",path.isEmpty()?initialFolder():baseOf(path)+".mallet.lin","Pointfile (*.lin *.pts)");
            if(!file.isEmpty()&&!showLeak(readFile(file)))error("В файле нужны точки X Y Z, по одной на строку");
        });
        action(map,"Скрыть линию утечки","",[this]{clearLeak();});
        action(map,"Свойства мира…","",[this]{worldProperties();});
        auto toolsMenu=menuBar()->addMenu("Инструменты");
        action(toolsMenu,"Сменить режим выделения","X",[this]{if(stack->currentIndex()<2){cancelGesture();e.cycle();}});
        for(int i=0;i<ToolCount;++i)action(toolsMenu,toolNames[i],toolKeys[i],[this,i]{if(!inCode())setTool(Tool(i));});
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        auto lightMenu=menuBar()->addMenu("Свет");
        action(lightMenu,"Профили и группы питания…","Ctrl+Shift+L",[this]{lightSetup();});
        action(lightMenu,"Проверить освещение","",[this]{lampReport();});
        action(lightMenu,"Поставить контроллер питания","",[this]{entity->setCurrentText("logic_scp_power");setTool(Entity);});
        action(lightMenu,"Предпросмотр DX11 · установленный BSP","Shift+F5",[this]{previewLights();});
        // ---> Chest-Software
        auto build=menuBar()->addMenu("Сборка");
        action(build,"Настройки компилятора…","Ctrl+F9",[this]{compilerSettings(true);});
        build->addSeparator();
        action(build,"Предварительная проверка VBSP","Shift+F9",[this]{compile(false,true);});
        action(build,"Проверить Lua","Ctrl+Return",[this]{validate();});
        action(build,"Собрать участок…","Alt+F9",[this]{chooseBuild(false,true);});
        action(build,"Быстро обновить BSP","Ctrl+Shift+F9",[this]{compile(false,false,Speed::Update);});
        action(build,"Выбрать тип сборки…","F9",[this]{compile(false);});
        action(build,"Собрать и запустить в SCP","F5",[this]{compile(true);});
        action(build,"Остановить игру","F11",[this]{live->stop();});
        action(build,"Остановить сборку","",[this]{if(busy)proc.kill();});
        action(build,"Открыть файл журнала","",[this]{
            if(path.isEmpty()||!QFileInfo(baseOf(path)+".mallet.log").isFile())notice("У этой карты ещё нет журнала сборки");
            else QDesktopServices::openUrl(QUrl::fromLocalFile(baseOf(path)+".mallet.log"));
        });
        action(build,"Журнал сборки","F8",[this]{log->setVisible(!log->isVisible());});
        auto help=menuBar()->addMenu("Справка");
        action(help,"Управление","F1",[this]{
            QMessageBox::information(this,"Mallet   /   Управление",
                "F2   Три проекции     F3   3D     F4   Lua\nF6   Камера игрока     F   Фокус     Home   Вся карта\n\n3D   Полёт WASD / ЦФЫВ. Тяни ПКМ для обзора. Z включает и выключает свободный обзор. Q и E — высота. Shift — ускорение.\nКолесо приближает. Средняя кнопка сдвигает вид.\nДля перемещения по одной оси тяни стрелку.\n\nShift+S   Выбор. Тяни за объект для переноса, с Shift для копии.\nПовторный клик или X   Размер → Поворот → Наклон.\nТяни за квадрат, круг или ромб. Alt отключает привязку.\nВ 2D можно перетащить центр вращения. Стрелки сдвигают на шаг.\nShift+V   Вершины и грани в 3D. Ctrl+Shift+D   Проём в стене.\nShift+B   Стена. Тяни ЛКМ на сетке или по поверхности в 3D.\nShift+R   Браш по двум углам. Глубина задаётся внизу.\nShift+T   Материал. ЛКМ берёт материал и настройки грани. Alt+ЛКМ сдвигает, с Shift вращает, с Ctrl масштабирует.\nПКМ наносит на грань, Shift+ПКМ на весь объект. Shift+A — библиотека.\n\nВ других режимах щелчок ПКМ открывает меню объекта.\nMake Hollow   Выбери один браш. Толщина со знаком минус строит наружу.\nCtrl+G   Сгруппировать     Ctrl+Shift+G   Разгруппировать\nShift+E   Сущность     Shift+X   Разрез     Shift+C   Камера\n\n2D   Колесо меняет масштаб, перетаскивание ПКМ сдвигает вид.\nAlt перебирает объекты под курсором. Ctrl добавляет к выбору.\n[ и ] меняют шаг сетки. Esc отменяет действие или снимает выделение.\n\nF10   Вернуть мышь   F11   Остановить тест\nAlt+F9   Участок     Ctrl+Shift+F9   Быстро обновить BSP\nF9   Выбрать тип сборки     F5   Собрать и запустить\nCtrl+Enter   Проверить Lua     F8   Журнал\n\nИгра   "+QDir::toNativeSeparators(game));
        });
    }
    void hollowDialog(){
        if(!e.canHollow()){notice("Для Make Hollow выбери один браш мира без displacement");return;}
        bool ok=false;
        V size=e.bounds().size();
        int initial=qBound(1,int(std::min({size.x(),size.y(),size.z()})/4),e.wallThickness);
        int value=QInputDialog::getInt(this,"Make Hollow","Толщина стенок в единицах карты\nПоложительная — внутрь, отрицательная — наружу",
                                        initial,-16384,16384,1,&ok);
        if(ok)e.makeHollow(value);
    }
    void openingDialog(){
        if(!e.canHollow()||!SolidOps::rect(e.obj())){notice("Выдели одну прямоугольную стену мира вдоль X или Y");return;}
        V size=e.obj().box.size();int along=size.x()>=size.y()?0:1;
        if(size[along]<3||size.z()<2){notice("Недостаточно места для проёма");return;}
        QDialog dlg(this);Ui::OpeningDialog form;form.setupUi(&dlg);
        auto type=form.type;auto width=form.width,height=form.height,offset=form.offset,sill=form.sill;
        width->setMaximum(int(size[along])-2);height->setMaximum(int(size.z())-1);
        offset->setMaximum(width->maximum());offset->setValue((size[along]-width->value())/2);
        if(along)form.offsetLabel->setText("От края −Y");
        sill->setMaximum(height->maximum());sill->setEnabled(false);
        connect(type,&QComboBox::currentIndexChanged,&dlg,[&](int i){
            sill->setEnabled(i);sill->setValue(i?qMin(40,int(size.z()/3)):0);
            height->setValue(i?qMin(64,int(size.z())-sill->value()-1):96);
        });
        connect(form.cancel,&QToolButton::clicked,&dlg,&QDialog::reject);
        bindButton(form.confirm,"",[&]{
            if(e.cutOpening(along,offset->value(),width->value(),sill->value(),height->value()))dlg.accept();
            else QMessageBox::warning(&dlg,"Проём","Оставь минимум одну единицу с обеих сторон и над проёмом.");
        });
        dlg.exec();
    }
    QMenu *objectMenu(){
        auto m=new QMenu(this);
        connect(m,&QMenu::aboutToHide,m,&QObject::deleteLater);
        auto item=[&](QAction *a,bool enabled){
            auto entry=m->addAction(a->text()+"\t"+a->shortcut().toString(QKeySequence::NativeText));
            entry->setEnabled(enabled);
            connect(entry,&QAction::triggered,a,&QAction::trigger);
        };
        bool active=e.active(),solid=active;
        for(int i:std::as_const(e.selected)){
            const auto &o=e.scene.objs.at(i);if(o.child<0||o.hidden)solid=false;
        }
        item(hollowAction,e.canHollow());
        item(openingAction,e.canHollow()&&SolidOps::rect(e.obj()));
        item(shapeAction,e.canHollow());
        auto split=m->addAction("Разрезать в 2D\tShift+X");
        split->setEnabled(e.canHollow());
        connect(split,&QAction::triggered,this,[this]{setTool(Clip);});
        item(rotateAction,active&&!e.displacement());
        m->addSeparator();
        item(groupAction,e.canGroup());item(ungroupAction,!e.selectedGroups().isEmpty());
        item(selectGroupAction,active&&!e.obj().group.isEmpty());
        m->addSeparator();
        item(tieAction,solid);
        item(untieAction,active&&e.selected.size()==1&&e.obj().child<0&&!e.obj().point&&!e.obj().hidden);
        m->addSeparator();
        item(copyAction,active);item(pasteAction,!e.clipboard.isEmpty());item(duplicateAction,active);item(eraseAction,active);
        return m;
    }
    void groupLabels(){
        if(!groupButton)return;
        auto mode=width()>=1480?Qt::ToolButtonTextBesideIcon:Qt::ToolButtonIconOnly;
        for(auto b:{groupButton,ungroupButton})b->setToolButtonStyle(mode);
    }
    void resizeEvent(QResizeEvent *event)override{QMainWindow::resizeEvent(event);groupLabels();fitQuickBar();}
    #include "formbindings.inl"
    void preview(){
        auto t=db->load(e.material.toLower().replace('\\','/'),96);
        if(!t.img.isNull())tex->setPixmap(QPixmap::fromImage(t.img));else tex->setText("—");
    }
    void browse(){
        QDialog dlg(this);Ui::MaterialBrowser form;form.setupUi(&dlg);
        auto search=form.search;auto view=form.view;auto count=form.count;
        auto prev=form.prev,next=form.next,apply=form.apply;apply->setIcon(glyph("paint"));
        int offset=0;
        auto populate=[&]{
            view->clear();auto matches=db->names.filter(search->text(),Qt::CaseInsensitive);
            int end=qMin(int(matches.size()),offset+40);
            count->setText(QString("%1–%2 из %3").arg(end?offset+1:0).arg(end).arg(matches.size()));
            prev->setEnabled(offset>0);next->setEnabled(end<matches.size());
            for(int i=offset;i<end;++i){
                auto &s=matches[i];auto t=db->load(s.toUtf8(),128);
                auto item=new QListWidgetItem(t.img.isNull()?glyph("box"):QIcon(QPixmap::fromImage(t.img)),s.section('/',-1),view);
                item->setToolTip(s);item->setData(Qt::UserRole,s);
                if(s==display(e.material))view->setCurrentItem(item);
            }
        };
        QTimer timer;timer.setInterval(220);timer.setSingleShot(true);
        connect(&timer,&QTimer::timeout,&dlg,populate);
        connect(search,&QLineEdit::textChanged,&dlg,[&]{offset=0;timer.start();});
        connect(prev,&QToolButton::clicked,&dlg,[&]{offset=qMax(0,offset-40);populate();});
        connect(next,&QToolButton::clicked,&dlg,[&]{offset+=40;populate();});
        connect(apply,&QToolButton::clicked,&dlg,&QDialog::accept);connect(view,&QListWidget::itemDoubleClicked,&dlg,&QDialog::accept);
        search->setText(display(e.material).section('/',0,-2));timer.stop();populate();
        if(dlg.exec()&&view->currentItem()){e.style={};material->setCurrentText(view->currentItem()->data(Qt::UserRole).toString());setTool(Paint);}
    }
    void pickColor(){
        if(!e.active())return;bool proj=e.obj().cls=="env_projectedtexture";B field=proj?"lightcolor":"_light";
        auto rgb=numbers(e.node().get(field));auto c=QColorDialog::getColor(QColor(rgb[0],rgb[1],rgb[2]),this,"Цвет источника");if(!c.isValid())return;
        B v=str(V(c.red(),c.green(),c.blue()));if(e.obj().cls!="light_dynamic")v+=" "+fmt(rgb[3]);e.property(field,v);
    }
    void worldProperties(){
        if(e.scene.doc.index("world")<0)return;
        auto &n=e.scene.doc.find("world");bool ok;
        auto val=QInputDialog::getText(this,"Мир","Материал неба  ·  skyname",QLineEdit::Normal,display(n.get("skyname")),&ok);
        if(ok&&!val.contains('"'))e.commit([&]{e.scene.doc.child("world").set("skyname",val.toUtf8());});
    }
    void addPair(QTableWidget *view){
        if(!e.active())return;bool out=view==io,ok;
        QString key=QInputDialog::getText(this,out?"Выход":"Свойство",out?"Событие":"Ключ",QLineEdit::Normal,out?"OnTrigger":"targetname",&ok);
        if(!ok||key.isEmpty()||key.contains('"')||key=="id")return;
        QString val=QInputDialog::getText(this,key,out?"Цель,вход,параметр,задержка,число вызовов":"Значение",QLineEdit::Normal,out?"alarm,Toggle,,0,-1":"",&ok);
        if(!ok||val.contains('"'))return;
        if(out)e.commit([&]{e.obj().node(e.scene.doc).child("connections").kv.append(Pair{key.toUtf8(),val.toUtf8()});});
        else e.property(key.toUtf8(),val.toUtf8());
    }
    void removePair(QTableWidget *view){
        int r=view->currentRow();if(!e.active()||r<0)return;
        if(view==props&&view->item(r,0)->data(Qt::UserRole).isValid()){notice("Обязательное поле грани");return;}
        if(view==io)e.commit([&]{e.obj().node(e.scene.doc).child("connections").kv.removeAt(r);});
        else{B key=props->item(r,0)->text().toUtf8();if(key!="classname"&&key!="origin"&&key!="id")e.property(key,{},true);}
    }
    void fill(QTableWidget *w,const QList<Pair> &kv){
        QSignalBlocker b(w);int scroll=w->verticalScrollBar()->value();
        w->clearContents();w->setRowCount(kv.size());int i=0;
        for(auto &pair:kv){
            auto key=new QTableWidgetItem(display(pair.key)),val=new QTableWidgetItem(display(pair.val));
            key->setFlags(key->flags()&~Qt::ItemIsEditable);key->setToolTip(key->text());val->setToolTip(val->text());
            if(pair.key=="id")val->setFlags(val->flags()&~Qt::ItemIsEditable);
            w->setItem(i,0,key);w->setItem(i,1,val);i++;
        }w->verticalScrollBar()->setValue(scroll);
    }
    bool cancelGesture(){
        bool placing=bool(e.pendingPrefab);
        if(placing)e.dropPrefab();
        bool was=world->cancelGesture()||placing;for(auto v:orth)was=v->cancelGesture()||was;return was;
    }
    void setHint(const QString &text){
        if(hint)hint->setText(text);
        else toolName->setToolTip(text);
    }
    void updateGuide(){
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        ui.lightKind->setVisible(!e.pendingPrefab&&e.tool==Light);
        // ---> Chest-Software
        if(e.pendingPrefab){toolName->setText("Префаб · ЛКМ");setHint("ЛКМ — поставить    Alt — без сетки    Esc / ПКМ — отменить");return;}
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        auto t=e.tool;toolName->setText(toolNames[t]);setHint(t==Light?QString("ЛКМ  поставить  ·  ")+display(e.lightClass)+(e.lightClass=="light_dynamic"?"  ·  "+lampNames[e.lampPreset]+"  "+display(e.lampGroup):QString()):guides[t]);
        // ---> Chest-Software
        wallFields->setVisible(t==Wall);blockFields->setVisible(t==Block);
        if(t==Paint&&stack->currentIndex()==1)setHint("Alt + ЛКМ   сдвиг UV    ·    + Shift   поворот    ·    + Ctrl   масштаб");
        if(t==Paint&&stack->currentIndex()==1&&world->mouseUV>=0)setHint("Тяни ЛКМ по грани    ·    Esc отменяет правку");
        if(t!=Select||!e.active())return;
        if(e.displacement()){setHint("Тяни для переноса    ·    Shift  копия");return;}
        bool three=stack->currentIndex()==1;
        switch(e.handles){
        case Handles::Size:
            toolName->setText(e.resizable()?"Выбор   /   Размер":"Выбор");
            setHint((e.resizable()?QString("Тяни квадрат    ·    "):QString())+"Shift  копия    ·    Клик или X  поворот");break;
        case Handles::Turn:
            toolName->setText("Выбор   /   Поворот");
            setHint((three?QString("Тяни круг"):QString("Тяни круг или центр"))+"    ·    Шаг 15°    ·    Alt  свободно    ·    X  далее");break;
        case Handles::Shear:
            toolName->setText("Выбор   /   Наклон");
            setHint("Тяни ромб    ·    Alt  без сетки    ·    Клик или X  размер");break;
        }
    }
    void refresh(bool geometry){
        if(geometry&&!sites.isEmpty())clearLeak();
        if(geometry||e.previewing)cancelGesture();
        updateGuide();
        if(geometry){
            QStringList rows;rows.reserve(e.scene.objs.size());
            for(auto &o:std::as_const(e.scene.objs))rows.append(display((o.layerHidden?B("[–] "):o.locked?B("[L] "):o.hidden?B("[H] "):B())+(o.name.isEmpty()?(o.cls=="solid"?B("Brush"):o.cls):o.name+" · "+o.cls)+"   #"+o.id+(o.model.size()?"   "+o.model:B())));
            int value=objects->verticalScrollBar()->value();names->setStringList(rows);objects->verticalScrollBar()->setValue(value);
            world->dirty();for(auto v:orth)v->dirty();
        }else{world->update();for(auto v:orth)v->update();}
        bool active=e.active();
        groupButton->setEnabled(e.canGroup());ungroupButton->setEnabled(!e.selectedGroups().isEmpty());
        transformPanel->setVisible(active);details->setEnabled(active);colPanel->setVisible(active&&e.obj().light);
        if(active){
            const auto &o=e.obj();const auto &n=e.node();
            QString s=e.selected.size()>1?QString("Выбрано   %1").arg(e.selected.size()):display(o.cls+"    #"+o.id);
            selection->setText(s);selection->setToolTip(o.helper()?s+"    ·    FGD   "+display(o.helperPath):s);
            auto r=e.bounds();V location=e.selectionPosition();bool canResize=e.resizable();
            for(int k=0;k<3;k++){
                QString axisName=QString("XYZ").mid(k,1);
                auto value=display(fmt(location[k])),size=display(fmt(r.size()[k]));
                xyz[k]->setText(value);xyz[k]->setCursorPosition(0);xyz[k]->setToolTip(axisName+"   "+value);
                dims[k]->setText(canResize?size:QString::number(r.size()[k],'g',4));
                dims[k]->setCursorPosition(0);dims[k]->setToolTip(axisName+"   "+size);dims[k]->setEnabled(canResize);
            }
            if(o.light){
                auto v=numbers(n.get(o.cls=="env_projectedtexture"?"lightcolor":"_light","255 255 255"));
                colSwatch->setStyleSheet(QString("background:%1").arg(QColor(v[0],v[1],v[2]).name()));
            }
            fill(props,n.kv);fill(io,n.find("connections").kv);
            if(!o.faces.isEmpty()&&(o.cls=="solid"||e.face>=0)){
                int j=e.face>=0&&e.face<o.faces.size()?e.face:0;
                const auto &side=o.side(std::as_const(e.scene.doc),j);
                QSignalBlocker block(props);
                for(auto key:QList<B>{"material","uaxis","vaxis","rotation","lightmapscale"}){
                    int r=props->rowCount();props->insertRow(r);auto item=new QTableWidgetItem(display(key));item->setFlags(item->flags()&~Qt::ItemIsEditable);
                    item->setData(Qt::UserRole,j);props->setItem(r,0,item);props->setItem(r,1,new QTableWidgetItem(display(side.get(key))));
                }
                selection->setToolTip("Параметры грани "+display(side.get("id"))+" · клик по грани в 3D");
            }
            objects->setCurrentIndex(filter->mapFromSource(names->index(e.current)));
        }else{
            selection->setText("Нет выделения");fill(props,{});fill(io,{});objects->clearSelection();
        }
        if(material->currentText()!=display(e.material)){
            QSignalBlocker block(material);material->setCurrentText(display(e.material));preview();
        }
        counts->setText(QString("%1 объектов     ·     %2 выбрано").arg(e.scene.objs.size()).arg(e.selected.size()));title();
    }
    void page(int i){
        if(world->walking&&i!=1)world->setWalking(false);
        cancelGesture();stack->setCurrentIndex(i);updateGuide();for(int j=0;j<4;++j)tabs[j]->setChecked(i==j);
        for(auto b:{marker,lighting,wire})b->setVisible(i==1);
        if(i==0){orth[0]->setFocus();if(needsFrame){needsFrame=false;QTimer::singleShot(0,this,[this]{for(auto v:orth)v->frame(true);});}}
        if(i==1)world->setFocus();
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if(i==2)editor()->setFocus();
        // ---> Chest-Software
        toolStrip->setVisible(i<2);title();
        groupButton->setVisible(i<2);ungroupButton->setVisible(i<2);syncControls();
    }
    void frame(bool all=false){if(stack->currentIndex()==0)for(auto v:orth)v->frame(all);else world->frame(all);}
    void setTool(Tool t){
        if(world->walking)world->setWalking(false);
        if(world->vertexMode&&!shapeAction->isChecked()){world->vertexMode=false;}
        if(t!=Paint)world->mouseUV=-1;
        if(t!=Select&&world->vertexMode){world->vertexMode=false;shapeAction->setChecked(false);}
        cancelGesture();e.resetHandles();e.tool=t;for(int i=0;i<ToolCount;++i)tools[i]->setChecked(i==t);
        if(t!=Select||shapeAction->isChecked()){
            e.multiClick=false;quickButtons.value("multi")->setChecked(false);
        }
        syncControls();updateGuide();
        if(t==Clip)page(0);
        if(stack->currentIndex()==0&&!orth[1]->hasFocus()&&!orth[2]->hasFocus())orth[0]->setFocus();
        if(stack->currentIndex()==1)world->setFocus();
        e.redraw();
    }
    bool inCode()const{return stack->currentIndex()==2;}
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    void history(bool next){if(inCode()){if(next)editor()->redo();else editor()->undo();}else e.history(next);}
    // ---> Chest-Software
    void title(){
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        bool dirty=e.dirty()||scriptsDirty();QString name=path.isEmpty()?"Новая карта":QFileInfo(path).fileName();
        setWindowTitle((dirty?"* ":"")+name+"   —   Mallet");docName->setText((dirty?"•  ":"")+(inCode()?QFileInfo(name).completeBaseName()+suffixes.value(scripts->currentIndex()):name));
        // ---> Chest-Software
    }

    #include "folders.inl"
    void notice(QString s){statusBar()->showMessage(s,6000);}
    void error(QString s){if(testing)qWarning()<<s;else QMessageBox::warning(this,"Mallet",s);}
    bool canLeave(){
        if(loading||busy){notice("Дождись окончания операции");return false;}
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if(!e.dirty()&&!scriptsDirty())return true;
        // ---> Chest-Software
        auto b=QMessageBox::question(this,"Mallet","Сохранить изменения карты и Lua?",QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel);
        return b==QMessageBox::Discard||(b==QMessageBox::Save&&save());
    }
    // Only intercept viewport input. Lua, property editors and the game keep their own keys.
    bool viewportKey(QObject *target,QKeyEvent *key){
        if(loading||stack->currentIndex()>1)return false;
        if(target!=world&&target!=orth[0]&&target!=orth[1]&&target!=orth[2])return false;
        if(key->modifiers()&(Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier))return false;
        if(target==world&&world->isMoveKey(key))return false;
        bool shift=key->modifiers()&Qt::ShiftModifier;
        int scan=key->nativeScanCode()&255;
        int k=key->key();
        if(!scan){
            auto ru=QString("ЫИУДЕЧСЯФКМ"),en=QString("SBELTXCZARV");
            int i=ru.indexOf(QChar(ushort(k)).toUpper());if(i>=0)k=en.at(i).unicode();
        }else{
            switch(scan){
                case 0x1f:k='S';break;case 0x30:k='B';break;case 0x12:k='E';break;
                case 0x26:k='L';break;case 0x14:k='T';break;case 0x2d:k='X';break;
                case 0x2e:k='C';break;case 0x2c:k='Z';break;case 0x1e:k='A';break;
                case 0x13:k='R';break;case 0x2f:k='V';break;
            }
        }
        int index=shift?QString("SBELTXCR").indexOf(QChar(ushort(k))):-1;
        if(index<0&&!(shift&&(k=='A'||k=='V'))&&!(!shift&&(k=='X'||(k=='Z'&&target==world))))return false;
        key->accept();
        if(key->type()==QEvent::KeyPress&&!key->isAutoRepeat()){
            if(index>=0)setTool(Tool(index));
            else if(k=='V')shapeAction->trigger();
            else if(k=='A')browse();
            else if(k=='Z')world->toggleLook();
            else{cancelGesture();e.cycle();}
        }
        return true;
    }
    bool eventFilter(QObject *watched,QEvent *event)override{
        if(watched==viewControls&&event->type()==QEvent::Resize){
            fitViewControls(static_cast<QResizeEvent*>(event)->size().width());
        }
        if((event->type()==QEvent::KeyPress||event->type()==QEvent::ShortcutOverride)
            &&viewportKey(watched,static_cast<QKeyEvent*>(event)))return true;
        if(stack->currentIndex()==1&&!loading&&isActiveWindow()&&
          (event->type()==QEvent::KeyPress||event->type()==QEvent::KeyRelease||event->type()==QEvent::ShortcutOverride)){
            QWidget *focus=QApplication::focusWidget();
            auto *key=static_cast<QKeyEvent*>(event);
            if(focus&&watched==focus&&focus->window()==this&&focus!=world&&!qobject_cast<QLineEdit*>(focus)
                &&!qobject_cast<QTextEdit*>(focus)&&!qobject_cast<QPlainTextEdit*>(focus)&&!qobject_cast<QAbstractSpinBox*>(focus)
                &&!qobject_cast<QComboBox*>(focus)&&!(key->modifiers()&(Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier))
                &&world->isMoveKey(key)){
                if(event->type()==QEvent::ShortcutOverride){event->accept();return true;}
                world->setFocus();QApplication::sendEvent(world,key);return true;
            }
        }
        return QMainWindow::eventFilter(watched,event);
    }
    void closeEvent(QCloseEvent *ev)override{if(!testing&&!canLeave())ev->ignore();else ev->accept();}
    static bool coordinates(QString s,V &at){
        auto xyz=s.simplified().split(' ');
        if(xyz.size()!=3)return false;
        for(int i=0;i<3;i++){
            bool ok=false;at[i]=xyz[i].toFloat(&ok);
            if(!ok||!qIsFinite(at[i]))return false;
        }
        return true;
    }
    void centerViews(V at){
        needsFrame=false;
        for(auto v:orth)v->centerOn(at);
    }
    #include "diagnostics.inl"
    void clearLeak(){
        sites.clear();world->leak.clear();world->update();
        for(auto v:orth){v->leak.clear();v->update();}
    }
    bool showLeak(const B &data){
        QList<V> points;
        for(auto line:data.split('\n')){
            if(line.trimmed().isEmpty())continue;
            V at;if(!coordinates(QString::fromLatin1(line),at))return false;
            points.append(at);
        }
        if(points.size()<2)return false;
        for(auto v:orth)v->leak=points;
        world->leak=points;sites=locateLeaks(e.scene,points);
        goSite(0,false);return true;
    }
    void newMap(){
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if(!canLeave())return;Scene s=emptyScene();s.resolver=resolverFor(db);s.index();resetBackup();clearLeak();path.clear();e.load(s);reference=e.scene;hiddenAction->setChecked(false);lua->clear();hasLua=false;loadUI();scripts->setCurrentIndex(0);
        // ---> Chest-Software
        lua->document()->setModified(false);needsFrame=true;tree();refresh(true);page(0);setTool(Wall);
        world->camera({-240,-240,192},45,-30);
    }
    void openDialog(){
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        auto p=QFileDialog::getOpenFileName(this,"Открыть карту или Lua",initialFolder(),"Карты и сценарии (*.vmf *.lua *.html *.css *.bsp)");
        // ---> Chest-Software
        if(!p.isEmpty())openEntry(p);
    }
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    void open(QString file,int view=1,bool showStart=false,int scriptIndex=0){
    // ---> Chest-Software
        if(!canLeave())return;loading=true;centralWidget()->setEnabled(false);notice("Чтение "+file);
        auto watch=new QFutureWatcher<Scene>(this);
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        connect(watch,&QFutureWatcherBase::finished,this,[this,watch,file,view,showStart,scriptIndex]{
        // ---> Chest-Software
            auto s=watch->result();watch->deleteLater();loading=false;centralWidget()->setEnabled(true);
            if(!s.error.isEmpty()){error(s.error);return;}
            resetBackup();clearLeak();path=QFileInfo(file).absoluteFilePath();e.load(std::move(s));reference=e.scene;hiddenAction->setChecked(false);QString script=baseOf(path)+".lua";
            hasLua=QFileInfo::exists(script);B data=readFile(script);
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            loadUI(baseOf(path));scripts->setCurrentIndex(scriptIndex);lua->setPlainText(display(data));lua->document()->setModified(false);scriptStatus->clear();
            // ---> Chest-Software
            needsFrame=true;refresh(true);tree();page(view);setTool(Select);world->spawn();
            if(showStart&&view==1&&e.showHelpers){
                for(int i=0;i<e.scene.objs.size();++i){
                    const auto &o=e.scene.objs.at(i);
                    if(o.cls=="info_player_start"&&o.playerStart()){e.choose(i);world->frame();break;}
                }
            }
            statusBar()->clearMessage();
        });
        watch->setFuture(QtConcurrent::run([file,db=db]{return Scene::load(file,resolverFor(db));}));
    }
    bool save(bool as=false){
        if(busy||loading)return false;
        QString target=path;
        if(as||target.isEmpty()){
            target=QFileDialog::getSaveFileName(this,"Сохранить карту",QDir(initialFolder()).filePath(path.isEmpty()?"untitled.vmf":QFileInfo(path).fileName()),"Source VMF (*.vmf)");
            if(target.isEmpty())return false;if(!target.endsWith(".vmf",Qt::CaseInsensitive))target+=".vmf";
        }
        bool different=target!=path;QString script=baseOf(target)+".lua";
        if(different&&QFileInfo::exists(script)&&QMessageBox::question(this,"Mallet","Рядом уже есть сценарий. Заменить "+script+"?")!=QMessageBox::Yes)return false;
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        for(int i=1;i<pages.size();++i){
            QString dest=baseOf(target)+suffixes[i];
            if((different&&QFile::exists(dest))||(!different&&pages[i]->document()->isModified()&&readFile(dest)!=originals[i])){
                if(QMessageBox::question(this,"Mallet","Заменить файл "+dest+"?")!=QMessageBox::Yes)return false;
            }
        }
        // ---> Chest-Software
        auto write=[&](QString file,const B &b){
            if(!saveFile(file,b)){error("Не удалось записать "+file);return false;}return true;
        };
        if((e.dirty()||different||!QFile::exists(target))&&!write(target,e.scene.doc.data()))return false;
        if(lua->document()->isModified()||different||(!hasLua&&!lua->toPlainText().isEmpty())){
            B text=lua->toPlainText().toUtf8();
            if(!lua->document()->isModified()&&hasLua)text=readFile(baseOf(path)+".lua");
            if(!write(script,text))return false;hasLua=true;
        }
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if(!saveUI(target,different))return false;
        // ---> Chest-Software
        if(different)clearLeak();e.saved=e.serial;path=target;lua->document()->setModified(false);tree();title();notice("Сохранено  ·  "+QDir::toNativeSeparators(path));return true;
    }
    bool validate(){
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        int index=0;
        // ---> Chest-Software
        QString result=checkLua(game,lua->toPlainText().toUtf8());
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if(result.isEmpty()){index=1;result=checkLua(game,clientLua->toPlainText().toUtf8());}
        // ---> Chest-Software
        if(result.isEmpty()){scriptStatus->setText("Lua 5.1   ✓");notice("Lua 5.1   ·   Ошибок синтаксиса нет");return true;}
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        scripts->setCurrentIndex(index);page(2);scriptStatus->setText("Ошибка Lua");log->show();log->appendPlainText(result);
        // ---> Chest-Software
        auto match=QRegularExpression(":(\\d+):").match(result);
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if(match.hasMatch()){editor()->setTextCursor(QTextCursor(editor()->document()->findBlockByNumber(match.captured(1).toInt()-1)));editor()->centerCursor();}
        // ---> Chest-Software
        return false;
    }
    #include "compiler.inl"
    int problemCount=0;
    QSaveFile buildLog;
    QElapsedTimer buildTime;
    void writeBuildLog(const QString &text){
        if(!buildLog.isOpen())return;
        auto bytes=text.toUtf8();
        if(buildLog.write(bytes)!=bytes.size())buildLog.cancelWriting();
    }
    void buildMessage(const QString &text){
        log->appendPlainText(text);
        writeBuildLog("\n"+text+"\n");
    }
    enum class Speed { Ask, Normal, Area, Update };
    Speed speed=Speed::Normal;
    Scene reference,buildScene;
    std::optional<FastMap::Stamp> stamp;
    QString patchFlag;
    B originalHash,fastOutput;
    void chooseBuild(bool launch,bool areaFirst=false){
        if(busy||loading)return;
        const Box changed=FastMap::changes(reference,e.scene);
        QSettings cfg(QSettings::IniFormat,QSettings::UserScope,"Mallet","Compiler");
        QDialog dialog(this);dialog.setWindowTitle(launch?"Сборка и запуск":"Сборка карты");
        QFormLayout layout(&dialog);layout.setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        QComboBox type;
        type.addItems({"Участок по изменениям со светом","Участок по выделению со светом",
                       expert?"Вся карта · "+profiles.at(profileIndex).name:QString("Вся карта · обычная сборка")});
        if(!launch)type.addItem("Обновить основной BSP без пересчёта света");
        if(!changed.valid())type.setCurrentIndex(areaFirst?(e.active()?1:0):2);
        QSpinBox margin;margin.setRange(0,8192);margin.setSingleStep(128);
        margin.setValue(cfg.value("margin",512).toInt());margin.setSuffix(" ед.");
        layout.addRow("Тип сборки",&type);layout.addRow("Отступ",&margin);
        QLabel info;info.setTextFormat(Qt::PlainText);info.setMinimumWidth(460);info.setWordWrap(true);
        info.setTextInteractionFlags(Qt::TextSelectableByMouse);layout.addRow(&info);
        QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        auto ok=buttons.button(QDialogButtonBox::Ok);ok->setText(launch?"Собрать и запустить":"Собрать");
        buttons.button(QDialogButtonBox::Cancel)->setText("Отмена");
        auto preview=[&]{
            int mode=type.currentIndex();margin.setEnabled(mode<2);ok->setEnabled(true);
            if(mode==2){info.setText("Сохранить карту и собрать весь BSP по настройкам Ctrl+F9.");return;}
            if(mode==3){info.setText("Обновить сущности или модели. При изменении геометрии полный VBSP сбросит свет и видимость.");return;}
            Box area=mode==0?changed:(e.active()?e.bounds():Box{});
            if(!area.valid()){
                info.setText(mode==0?"С открытия или последней сборки изменений нет. Выбери участок вручную или собери всю карту.":"Сначала выдели объекты в редакторе.");
                ok->setEnabled(false);return;
            }
            area=FastMap::expanded(area,margin.value());
            int count=0,lights=0;
            for(const auto &o:std::as_const(e.scene.objs))if(!o.hidden&&FastMap::overlaps(area,o.box)){
                ++count;if(FastMap::bakedLight(o))++lights;
            }
            ok->setEnabled(count>0);
            QString name=path.isEmpty()?"имя":QFileInfo(path).completeBaseName();
            info.setText(QString("Границы   %1 … %2\nОбъектов   %3 из %4    ·    Источников света   %5\n%6\nУчасток заменит %7.bsp рядом с VMF.%8")
                .arg(display(str(area.lo)),display(str(area.hi))).arg(count).arg(e.scene.objs.size()).arg(lights)
                .arg(!count?"Увеличь отступ.":!lights?"Нет источников для запекания. Увеличь отступ или добавь light.":"VBSP → полный VVIS → VRAD").arg(name).arg(launch?"\nВ игре также будет заменён maps/"+name+".bsp.":QString()));
        };
        connect(&type,&QComboBox::currentIndexChanged,&dialog,preview);
        connect(&margin,&QSpinBox::valueChanged,&dialog,preview);
        connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        layout.addRow(&buttons);preview();if(!dialog.exec())return;
        int mode=type.currentIndex();
        if(mode<2)cfg.setValue("margin",margin.value());
        compile(launch,false,mode<2?Speed::Area:mode==2?Speed::Normal:Speed::Update,margin.value(),mode==1);
    }
    void compile(bool launch,bool preflight=false,Speed requested=Speed::Ask,int margin=512,bool selectionOnly=false){
        if(live->active()){page(3);notice("Останови текущий тест через F11");return;}
        if(busy||loading)return;
        if(requested==Speed::Ask){
            if(!preflight&&!testing){chooseBuild(launch);return;}
            requested=Speed::Normal;
        }
        job=options;speed=requested;stamp.reset();patchFlag.clear();originalHash.clear();fastOutput.clear();
        bool local=speed==Speed::Area,fast=speed!=Speed::Normal;
        QString summary;
        if(local){
            Box area=selectionOnly?e.bounds():FastMap::changes(reference,e.scene);
            auto problem=FastMap::region(e.scene,area,margin,buildScene,summary);
            if(!problem.isEmpty()){error(problem);return;}
        }else buildScene=e.scene;
        if(launch){
            if(job.exe.isEmpty())job.exe=autoExe(gameRoot());
            if(!validExe(job.exe)){
                job.exe=QFileDialog::getOpenFileName(this,"Укажи EXE игры",gameRoot(),"Игры (*.exe)");
                if(!validExe(job.exe))return;
                options.exe=job.exe;
                QSettings(QSettings::IniFormat,QSettings::UserScope,"Mallet","Compiler").setValue("gameExe",job.exe);
            }
        }
        auto plan=expert?profiles.at(profileIndex):basicProfile("Обычный",job.vis,job.light,job.bounces);
        if(local){
            auto quick=basicProfile("Участок · полный VVIS и VRAD",1,job.light,job.bounces);
            for(auto &step:quick.steps)for(const auto &configured:std::as_const(plan.steps))
                if(step.kind==configured.kind){step.program=configured.program;break;}
            plan=quick;
        }else if(preflight||fast){
            BuildStep vbsp{"vbsp","vbsp.exe","-game $game $vmf"};
            for(auto &step:plan.steps)if(step.kind=="vbsp"){vbsp.program=step.program;break;}
            plan={fast?"Быстрое обновление":"Проверка герметичности",{vbsp}};
        }
        auto issuePlan=checkSteps(plan,job.folder);
        if(!issuePlan.isEmpty()){error(issuePlan);return;}
        commands.clear();ranVBSP=ranVVIS=ranVRAD=false;
        for(auto &step:plan.steps)if(step.enabled){
            commands.append(step);ranVBSP|=step.kind=="vbsp";ranVVIS|=step.kind=="vvis";ranVRAD|=step.kind=="vrad";
        }
        if(!preflight&&!fast&&(!validate()||!save()))return;
        if((speed==Speed::Update||(local&&path.isEmpty()))&&!save())return;
        if(preflight&&path.isEmpty())QDir().mkpath(QDir::tempPath()+"/MalletChecks");
        QString name=QFileInfo(path).completeBaseName();
        if(preflight)name="mallet_check";
        if(!QRegularExpression("^[a-zA-Z0-9_][a-zA-Z0-9_-]{0,62}$").match(name).hasMatch()){
            error("Для сборки сохрани карту с коротким именем из латинских букв, цифр, _ или -");return;
        }
        buildBase=path.isEmpty()?QDir::tempPath()+"/MalletChecks/"+QString::number(QCoreApplication::applicationPid()):baseOf(path);
        if(preflight)buildBase+=".check";
        if(!preflight&&!local&&ranVBSP&&(!expert||fast)){
            stamp.emplace(buildScene.doc,game,programPath(commands.first(),job.folder),job.scale);
        }
        if(speed==Speed::Update){
            B previous=readFile(buildBase+".bsp");
            originalHash=FastMap::digest(previous);
            patchFlag=stamp->mode(readFile(buildBase+".mallet.cache"),previous);
            if(patchFlag=="skip"){notice("BSP уже соответствует карте. Для пересчёта ресурсов используй F9.");return;}
            if(!patchFlag.isEmpty())commands.first().args="-game $game "+patchFlag+" $vmf";
            summary=patchFlag.isEmpty()?"Полный VBSP без VVIS и VRAD. Видимость и запечённое освещение будут сброшены.":
                "VBSP "+patchFlag+" · без перерасчёта видимости и света.";
        }
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        assets={};publishUI=false;
        if(!preflight&&(!fast||launch)){
            QString err;
        // ---> Chest-Software
            if(local){
                // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
                for(int i=1;i<pages.size();++i){
                    QFileInfo f(baseOf(path)+suffixes[i]);
                    if(!pages[i]->document()->isModified()&&f.exists()&&(!f.isReadable()||f.size()>(i==1?2097152:262144))){
                        error("Файл недоступен или слишком велик: "+f.filePath());return;
                    }
                }
                assets.client=readFile(baseOf(path)+suffixes[1]);
                assets.css=readFile(baseOf(path)+suffixes[3]);
                if(clientLua->document()->isModified())assets.client=clientLua->toPlainText().toUtf8();
                assets.html=html->document()->isModified()?html->toPlainText().toUtf8():readFile(baseOf(path)+".html");
                if(css->document()->isModified())assets.css=css->toPlainText().toUtf8();
                err=validateUI(baseOf(path),assets);
            }else err=prepareUI(baseOf(path),assets);
            if(!err.isEmpty()){error(err);return;}
            publishUI=assets.any()||QFile::exists(game+"/lua/mallet/"+name+".client.approved");
        }
        if(launch&&local&&publishUI&&QMessageBox::question(this,"Mallet","Установить клиентский код и интерфейс участка? Публикуй только проверенный код.")!=QMessageBox::Yes)return;
                // ---> Chest-Software
        if(launch&&!local&&QMessageBox::question(this,"Публикация в SCP",QString(
            "Собрать %1, записать BSP и Lua в %2/maps и запустить %3?\n\n"
            "Будет установлен серверный загрузчик lua/game/server/mallet_%1.lua. "
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            "Будут опубликованы клиентский Lua, HTML и CSS карты. Публикуй только проверенный код.").arg(name,game,job.exe))!=QMessageBox::Yes)return;
        if(!launch&&!local&&!preflight&&(publishUI||QFileInfo::exists(buildBase+".bsp"))&&!testing&&QMessageBox::question(this,"Сборка",summary+(publishUI?"\nОпубликовать клиентский Lua, HTML и CSS в игре? Код получит права клиента.":"")+"\nОбновить "+buildBase+".bsp?")!=QMessageBox::Yes)return;
            // ---> Chest-Software
        stage=std::make_unique<QTemporaryDir>(QDir::tempPath()+"/Mallet-XXXXXX");
        stageBase=stage->path()+"/"+name;
        if(!stage->isValid()||((preflight||fast)?!saveFile(stageBase+".vmf",buildScene.doc.data()):
           (!QFile::copy(path,stageBase+".vmf")||(hasLua&&!QFile::copy(buildBase+".lua",stageBase+".lua"))||(!hasLua&&!saveFile(stageBase+".lua",{}))))){
            stage.reset();error("Не удалось подготовить каталог сборки");return;
        }
        if(stamp&&!fast){
            // A VMF opened from Hammer can have different whitespace and comments.
            B source=readFile(stageBase+".vmf");
            try{if(source!=buildScene.doc.data()&&Parser(source).parse().data()!=buildScene.doc.data())stamp.reset();}
            catch(const QString &){stamp.reset();}
        }
        if(!patchFlag.isEmpty()&&(!QFile::copy(buildBase+".bsp",stageBase+".bsp")||
           FastMap::digest(readFile(stageBase+".bsp"))!=originalHash)){
            stage.reset();error("Не удалось подготовить проверенную копию BSP");return;
        }
        if(!ranVBSP){
            if(!QFile::copy(buildBase+".bsp",stageBase+".bsp")){
                stage.reset();error("Для сборки без VBSP нужен готовый BSP рядом с картой. Включи VBSP.");return;
            }
            if(ranVVIS&&!QFile::copy(buildBase+".prt",stageBase+".prt")){
                stage.reset();error("Для VVIS нужен файл порталов PRT. Включи VBSP или выбери только VRAD.");return;
            }
        }
        checking=preflight;buildSerial=e.serial;
        QString issue=(checking||fast)?QString():checkLua(game,readFile(stageBase+".lua"));
        if(!issue.isEmpty()){error(issue);stage.reset();return;}
        busy=true;launching=launch;buildBtn->setEnabled(false);run->setEnabled(false);log->clear();log->show();
        buildTime.start();
        buildLog.setFileName(buildBase+".mallet.log");
        if(!buildLog.open(QIODevice::WriteOnly))log->appendPlainText("Не удалось открыть журнал   "+buildLog.errorString());
        buildMessage(QDateTime::currentDateTime().toString(Qt::ISODate)+"   "+path);
        if(fast)buildMessage(summary);
        auto problems=inspectMap(buildScene,*db);
        bool fatal=std::any_of(problems.cbegin(),problems.cend(),[](const auto &p){return p.error;});
        if(checking){
            auto luaIssue=checkLua(game,lua->toPlainText().toUtf8());
            if(!luaIssue.isEmpty())problems.append({-1,-1,luaIssue,true});
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            auto clientIssue=checkLua(game,clientLua->toPlainText().toUtf8());
            if(!clientIssue.isEmpty())problems.append({-1,-1,"Клиент Lua · "+clientIssue,true});
            fatal=fatal||!clientIssue.isEmpty()||!luaIssue.isEmpty();
            // ---> Chest-Software
        }
        problemCount=problems.size();
        for(auto &item:problems){
            QString id=item.object<0?QString():" #"+display(buildScene.objs.at(item.object).id);
            buildMessage(QString(item.error?"Ошибка":"Предупреждение")+id+"   "+item.text);
        }
        if(fatal){finish("Исправь ошибки объектов перед VBSP (Alt+P)");return;}
        if(!ranVBSP)buildMessage("VBSP отключён. Герметичность не проверялась.");
        int pbr=fast&&QFileInfo(game).fileName().compare("scp",Qt::CaseInsensitive)!=0?0:mountForBake(*db,stage->path(),buildScene);
        if(pbr<0){finish("Не удалось подготовить материалы для расчёта освещения");return;}
        buildMessage(QString("Подготовлено PBR-материалов для VRAD   %1").arg(pbr));
        buildMessage("Профиль   ·   "+plan.name);
        passes={};
        if(job.split&&ranVBSP){
            int limit=8192;
            for(const auto &cmd:std::as_const(commands))if(cmd.kind=="vbsp"){
                limit=FastMap::entityLimit(programPath(cmd,job.folder));
                break;
            }
            buildMessage(QString("Лимит входных сущностей VBSP   %1").arg(limit));
            auto problem=passes.prepare(buildScene.doc,stageBase+".vmf",false,limit);
            if(!problem.isEmpty()){finish(problem);return;}
        }
        if(!checking&&!passes.props.isEmpty()){
            for(int i=0;i<commands.size();++i)if(commands.at(i).kind=="vbsp"){
                BuildStep props=commands.at(i);props.kind="props";props.args="-game $game -onlyprops $vmf";
                commands.insert(i+1,props);break;
            }
            buildMessage(QString("Раздельная сборка   ·   %1 сущностей   ·   %2 статических моделей. Оптимизация NODRAW во временной копии.").arg(passes.total).arg(passes.statics));
        }
        nextStage();
    }
    void finish(QString info){
        passes={};buildScene={};busy=false;buildBtn->setEnabled(true);run->setEnabled(true);buildMessage(info);
        writeBuildLog(QString("Время сборки: %1 с\n").arg(buildTime.elapsed()/1000.,0,'f',2));
        if(buildLog.isOpen()&&buildLog.commit())log->appendPlainText("Журнал   "+buildLog.fileName());
        else{
            info+="   ·   Не удалось сохранить журнал";
            log->appendPlainText(info+"   "+buildLog.errorString());log->show();
        }
        notice(info);stage.reset();tree();
    }
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    #include "publish.inl"
    // ---> Chest-Software
    void nextStage(){
        if(commands.isEmpty()){
            if(checking){
                if(buildSerial!=e.serial){finish("Карта изменена во время проверки. Повтори Shift+F9.");return;}
                if(!readFile(stageBase+".bsp").startsWith("VBSP")||!QFileInfo(stageBase+".prt").isFile()){
                    finish("VBSP не подтвердил герметичность. Проверь журнал.");return;
                }
                finish(QString("VBSP не обнаружил утечки в мир. Замечаний: %1 · Alt+P").arg(problemCount));return;
            }
            B data=readFile(stageBase+".bsp"),code=readFile(stageBase+".lua");
            if(!data.startsWith("VBSP")){finish("Ошибка. Не получен BSP");return;}
            int ldr=lumpSize(data,8),hdr=lumpSize(data,53);
            buildMessage(QString("Освещение BSP   LDR %1 байт   ·   HDR %2 байт").arg(ldr).arg(hdr));
            if(ldr<0||hdr<0||(ranVRAD&&((job.light!=2&&ldr==0)||(job.light!=1&&hdr==0))&&(lumpSize(data,15)>0||lumpSize(data,54)>0))){
                finish("Ошибка VRAD. В BSP нет рассчитанных карт света. Предыдущий файл сохранён.");return;
            }
            if(!ranVRAD)buildMessage("VRAD отключён в профиле");
            else if(!ldr&&!hdr)buildMessage("Нет запечённого света. Для VRAD добавь light или light_spot. light_dynamic работает в игре.");
            auto target=buildBase+".bsp";
            bool fast=speed!=Speed::Normal;
            if(fast){
                if(buildSerial!=e.serial){finish("Карта изменена во время сборки. Повтори запуск.");return;}
                if(lumpSize(data,0)<=0||lumpSize(data,14)<=0||
                   (patchFlag.isEmpty()&&!QFileInfo::exists(stageBase+".prt"))){
                    finish("Неполный результат VBSP. Предыдущий файл сохранён.");return;
                }
                if(speed==Speed::Update){
                    B old=readFile(target);
                    if(FastMap::digest(old)!=originalHash){finish("BSP изменён извне. Запись отменена.");return;}
                    if(!patchFlag.isEmpty()&&!FastMap::preserved(old,data)){
                        finish("VBSP изменил геометрию, видимость или свет. Исходный BSP сохранён. Используй F9.");return;
                    }
                    if(!old.isEmpty()&&!saveFile(target+".bak",old)){finish("Не удалось сохранить копию BSP");return;}
                }
            }
            if(!saveFile(target,data)||(!fast&&!QFile::exists(buildBase+".lua")&&!saveFile(buildBase+".lua",code))){
                finish("Ошибка записи BSP или Lua");return;
            }
            if(ranVBSP&&!ranVVIS&&QFile::exists(stageBase+".prt")&&!saveFile(buildBase+".prt",readFile(stageBase+".prt")))
                buildMessage("Не удалось сохранить PRT рядом с BSP");
            if(speed!=Speed::Area&&ranVBSP){
                reference=buildScene;
                if(stamp){
                    if(!saveFile(buildBase+".mallet.cache",stamp->record(data)))
                        buildMessage("Кэш не записан. Следующий быстрый запуск проверит карту заново.");
                }
            }
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            if(publishUI&&(!launching||fast)){
                if(!installUI(game,QFileInfo(buildBase).fileName(),assets)){finish("Не удалось установить клиентский интерфейс карты");return;}
                buildMessage("Установлен интерфейс карты в ui/maps/"+QFileInfo(buildBase).fileName());
            }
            // ---> Chest-Software
            if(speed==Speed::Area&&launching){
                QString map=QFileInfo(buildBase).fileName();
                QString dst=game+"/maps/"+map+".bsp";
                if(QFileInfo(dst)!=QFileInfo(target)&&!saveFile(dst,data)){
                    finish("Участок собран, но запись в maps не удалась.");return;
                }
                buildMessage("Запуск участка   +map "+map);log->hide();page(3);
                if(!live->launch(game,map,job.exe)){log->show();finish("Участок собран, но игра не запустилась.");return;}
            }
            if(fast){finish((speed==Speed::Area?"Собран только участок   ·   ":"Готово   ·   ")+target);return;}
            hasLua=true;
            if(launching){
                QString name=QFileInfo(buildBase).fileName();
                if(!publish(game,name,data,code)){finish("Ошибка публикации. Проверь файлы в maps и lua/game/server");return;}
                buildMessage("Запуск игры   "+job.exe+"   -game "+game);log->hide();page(3);
                if(!live->launch(game,name,job.exe)){log->show();finish("Не удалось запустить тестовый клиент");return;}
            }
            finish("Готово   ·   "+target+"   +   "+QFileInfo(buildBase).fileName()+".lua");return;
        }
        BuildStep step=commands.takeFirst();currentStage=step.kind;
        QString folder=job.folder;
        auto program=programPath(step,folder);
        auto args=expandArgs(step.args,{{"$game",QFileInfo::exists(stage->path()+"/gameinfo.txt")?stage->path():game},{"$path",stage->path()},
            {"$file",QFileInfo(stageBase).fileName()},{"$vmf",stageBase+".vmf"},{"$bsp",stageBase+".bsp"},
            {"$source",QFileInfo(buildBase).absolutePath()}});
        if(currentStage=="props"){
            if(!QFile::copy(stageBase+".prt",stageBase+".portals")||!saveFile(stageBase+".vmf",passes.props)){
                finish("Не удалось подготовить проход статических моделей");return;
            }
        }
        if(currentStage=="vrad")job.light=args.contains("-both")?0:args.contains("-hdr")?2:1;
        QStringList flags;
        if(currentStage=="vbsp"&&patchFlag.isEmpty()&&!args.contains("-leaktest"))flags<<"-leaktest";
        if(currentStage!="tool"&&job.threads&&!args.contains("-threads"))flags<<"-threads"<<QString::number(job.threads);
        int factor=job.scale?(1<<(job.scale-1)):(passes.props.isEmpty()&&passes.total<8191?1:2);
        if((currentStage=="vbsp"||currentStage=="props")&&factor>1&&!args.contains("-luxelscale"))flags<<"-luxelscale"<<QString::number(factor);
        args=flags+args;
        QStringList shown=args;for(auto &arg:shown)if(arg.contains(' '))arg='"'+arg+'"';
        buildMessage("\n→ "+program+"  "+shown.join(" ")+"\n");
        proc.setWorkingDirectory(currentStage=="tool"?stage->path():QFileInfo(program).absolutePath());
        proc.start(program,args);
    }
    ~Window(){qApp->removeEventFilter(this);}
    Window(){
        compilerSettings(false);
        connect(&backupTimer,&QTimer::timeout,this,[this]{
            if(!testing&&!backup())notice("Не удалось создать резервную копию");
        });backupTimer.start(60000);
        ui.setupUi(this);setWindowIcon(glyph("logo"));menus();bindForm();
        statusBar()->setSizeGripEnabled(false);statusBar()->addWidget(label("  SCP  /  Final Death","ok"));statusBar()->addWidget(label("     "));statusBar()->addWidget(counts,1);
        statusBar()->addPermanentWidget(coords);statusBar()->addPermanentWidget(label("    F1   Управление     ","dim"));
        e.icon=[this](const Obj &o){return editorIcons.image(o);};
        e.redraw=[this]{for(auto v:orth)v->update();world->update();};
        e.changed=[this](bool geo){refresh(geo);};e.message=[this](QString s){notice(s);};
        e.contextMenu=[this](QPoint p){if(!loading&&stack->currentIndex()<2)objectMenu()->popup(p);};
        e.position=[this](V v){coords->setText(QString("X  %1      Y  %2      Z  %3").arg(v.x()).arg(v.y()).arg(v.z()));};
        proc.setProcessChannelMode(QProcess::MergedChannels);
        connect(&proc,&QProcess::readyReadStandardOutput,this,[this]{
            auto bytes=proc.readAllStandardOutput();
            if(speed!=Speed::Normal)fastOutput+=bytes;
            QString out=QString::fromLocal8Bit(bytes);log->moveCursor(QTextCursor::End);log->insertPlainText(out);writeBuildLog(out);log->ensureCursorVisible();
        });
        connect(&proc,&QProcess::finished,this,[this](int exitCode,QProcess::ExitStatus mode){
            if(!busy)return;
            if(currentStage=="vbsp"&&QFile::exists(stageBase+".lin")){
                if(speed==Speed::Area){finish("Утечка в тестовом участке. Увеличь отступ.");return;}
                bool portal=QFile::exists(stageBase+".prt")&&readFile(stageBase+".log").toLower().contains("areaportal leak");
                auto data=readFile(stageBase+".lin");
                buildMessage((saveFile(buildBase+".mallet.lin",data)?"Линия сохранена   ":"Не удалось записать   ")+buildBase+".mallet.lin");
                clearLeak();
                if(!portal){
                    if(buildSerial!=e.serial){finish("Обнаружена утечка. Карта изменена, повтори проверку.");return;}
                    if(!showLeak(data)){finish("Утечка в мир. Проверь файл .mallet.lin");return;}
                    for(auto &s:sites)buildMessage(s.text+"   "+display(str(s.at)));
                    finish("Утечка в мир · Alt+L для 3D · "+sites.first().text);return;
                }
                problemCount++;
                buildMessage("Предупреждение areaportal. Есть .prt, продолжаю VVIS и VRAD.");
            }
            if(exitCode||mode!=QProcess::NormalExit){finish("Ошибка компиляции  ·  "+currentStage+"  ·  "+QString::number(exitCode));return;}
            if(speed!=Speed::Normal&&(fastOutput.contains("Error! prop_static")||
               fastOutput.contains("Error loading studio model")||fastOutput.contains("Error! To use model"))){
                finish("VBSP отклонил модель. BSP не заменён. Проверь prop_static в журнале.");return;
            }
            if(currentStage=="vbsp"&&speed!=Speed::Area&&patchFlag.isEmpty())clearLeak();
            if(currentStage=="props"&&!QFile::exists(stageBase+".prt")&&!QFile::copy(stageBase+".portals",stageBase+".prt")){
                finish("Не удалось восстановить порталы для VVIS");return;
            }
            nextStage();
        });
        connect(&proc,&QProcess::errorOccurred,this,[this](auto err){if(busy&&err==QProcess::FailedToStart)finish("Не найден компилятор  ·  "+proc.program());});
        page(1);setTool(Select);qApp->installEventFilter(this);
    }
};
#include "test.h"
int main(int argc,char **argv){
    QSurfaceFormat fmt;fmt.setVersion(3,3);fmt.setProfile(QSurfaceFormat::CoreProfile);fmt.setDepthBufferSize(24);fmt.setSamples(4);QSurfaceFormat::setDefaultFormat(fmt);
    QApplication app(argc,argv);app.setStyle("Fusion");app.setFont(QFont("Segoe UI",10));app.setStyleSheet(QString::fromUtf8(theme));
    QPalette palette=app.palette();palette.setColor(QPalette::Highlight,QColor("#575757"));palette.setColor(QPalette::HighlightedText,QColor("#ffffff"));palette.setColor(QPalette::Accent,QColor("#a6a6a6"));palette.setColor(QPalette::Base,QColor("#1f1f1f"));palette.setColor(QPalette::Text,QColor("#e2e2e2"));
    palette.setColor(QPalette::Window,QColor("#2a2a2a"));palette.setColor(QPalette::ButtonText,QColor("#e3e3e3"));palette.setColor(QPalette::WindowText,QColor("#e3e3e3"));app.setPalette(palette);
    Window win;QStringList args=app.arguments();
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    if(args.size()>2&&(args[1]=="--check"||args[1]=="--check-edit"||args[1]=="--check-project"||args[1]=="--check-fast"||args[1]=="--check-ui"||args[1]=="--check-lights"))return selfTest(app,win,args[2]);
    // ---> Chest-Software
    win.initFolder();win.showMaximized();
    if(args.size()>1&&QFileInfo(args[1]).isDir()){win.setMapsFolder(args[1]);win.newMap();}
    else if(args.size()>1&&QFileInfo::exists(args[1])){win.newMap();win.openEntry(QFileInfo(args[1]).absoluteFilePath());}
    else win.newMap();
    return app.exec();
}
