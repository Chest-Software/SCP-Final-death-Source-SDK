// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    QTabWidget *scripts=new QTabWidget;
    LuaEdit *clientLua=new LuaEdit;
    QPlainTextEdit *html=new QPlainTextEdit,*css=new QPlainTextEdit;
    QList<QPlainTextEdit*> pages{lua,clientLua,html,css};
    QStringList suffixes{".lua",".client.lua",".html",".css"};
    QList<B> originals{{},{},{},{}};
    QPlainTextEdit *editor()const{return pages.value(scripts->currentIndex(),lua);}
    bool scriptsDirty()const{
        for(auto p:pages)if(p->document()->isModified())return true;
        return false;
    }
    void setupScripts(){
        QStringList labels{"Сервер Lua","Клиент Lua","HTML","CSS"};
        for(int i=0;i<pages.size();++i){
            auto p=pages[i];p->setFont(lua->font());p->setLineWrapMode(QPlainTextEdit::NoWrap);
            scripts->addTab(p,labels[i]);scripts->setTabToolTip(i,"<map>"+suffixes[i]);
            connect(p->document(),&QTextDocument::modificationChanged,this,[this,i,labels](bool changed){
                scripts->setTabText(i,labels[i]+(changed?" *":""));title();scriptStatus->clear();
            });
        }
        clientLua->setPlaceholderText("local map = ...\nui.ReplaceHTML(\"hud.CHudSCPStatus\", map.html, function(doc)\n    doc:SetData({title=map.name})\nend)");
        html->setPlaceholderText("<link rel=\"stylesheet\" href=\"style.css\">\n<body><div id=\"title\"></div></body>");
        css->setPlaceholderText("#title { color: #ffffff; font-size: 24dp; }");
        ui.luaEditorLayout->addWidget(scripts);
        connect(scripts,&QTabWidget::currentChanged,this,[this](int i){
            ui.insertXYZ->setEnabled(i<2);ui.insertEvent->setEnabled(i<2);title();
        });
    }
    void loadUI(QString base={}){
        for(int i=1;i<pages.size();++i){
            originals[i]=base.isEmpty()?B():readFile(base+suffixes[i]);
            pages[i]->setPlainText(QString::fromUtf8(originals[i]));
            pages[i]->document()->setModified(false);
        }
    }
    bool saveUI(QString target,bool different){
        for(int i=1;i<pages.size();++i){
            auto p=pages[i];bool dirty=p->document()->isModified();
            if(!dirty&&!different)continue;
            auto dst=baseOf(target)+suffixes[i];
            B data=dirty?p->toPlainText().toUtf8():originals[i];
            if(different&&data.isEmpty()&&!QFile::exists(dst))continue;
            if(!saveFile(dst,data)){error("Не удалось записать "+dst);return false;}
            originals[i]=data;p->document()->setModified(false);
        }
        return true;
    }
// ---> Chest-Software
