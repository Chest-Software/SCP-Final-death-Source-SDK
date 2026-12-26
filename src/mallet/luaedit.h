// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "model.h"
static QString checkLua(const QString &game,const B &data){
    if(data.size()>2097152||data.startsWith('\x1b')||data.contains('\0'))return "Ожидается текст Lua до 2 МБ";
    QLibrary lib(game+"/bin/x64/lua51.dll");
    auto create=reinterpret_cast<void*(*)()>(lib.resolve("luaL_newstate"));
    auto parse=reinterpret_cast<int(*)(void*,const char*,size_t,const char*)>(lib.resolve("luaL_loadbuffer"));
    auto error=reinterpret_cast<const char*(*)(void*,int,size_t*)>(lib.resolve("lua_tolstring"));
    auto close=reinterpret_cast<void(*)(void*)>(lib.resolve("lua_close"));
    if(!create||!parse||!error||!close)return "Недоступна lua51.dll игры. "+lib.errorString();
    void *L=create();if(!L)return "Не удалось создать состояние Lua";
    QString result;
    if(parse(L,data.constData(),data.size(),"@map.lua"))result=QString::fromUtf8(error(L,-1,nullptr));
    close(L);return result;
}
class LuaColors:public QSyntaxHighlighter{
    QList<QPair<QRegularExpression,QColor>> rules;
public:
    explicit LuaColors(QTextDocument *doc):QSyntaxHighlighter(doc){
        rules={
            {QRegularExpression(R"(\b(and|break|do|else|elseif|end|false|for|function|if|in|local|nil|not|or|repeat|return|then|true|until|while)\b)"),QColor("#f4f4f4")},
            {QRegularExpression(R"(\b[0-9]+(\.[0-9]+)?\b)"),amber},
            {QRegularExpression(R"(\b[a-zA-Z_]\w*(?=\s*\())"),mint},
            {QRegularExpression(R"(\b(hook|gpGlobals|gEntList|UTIL|_R|NULL)\b)"),QColor("#dddddd")},
            {QRegularExpression(R"re("(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')re"),QColor("#e8cb8d")},
            {QRegularExpression("--.*"),QColor("#878787")}
        };
    }
    void highlightBlock(const QString &text)override{
        for(auto &r:std::as_const(rules)){
            auto it=r.first.globalMatch(text);while(it.hasNext()){auto m=it.next();setFormat(m.capturedStart(),m.capturedLength(),r.second);}
        }
    }
};
class LuaEdit:public QPlainTextEdit{
    QWidget margin;
public:
    LuaEdit():margin(this){
        setFont(QFont("Consolas",11));setLineWrapMode(NoWrap);setTabStopDistance(fontMetrics().horizontalAdvance(' ')*4);
        setViewportMargins(54,0,0,0);margin.installEventFilter(this);
        connect(this,&QPlainTextEdit::updateRequest,this,[this]{margin.update();});
        new LuaColors(document());
    }
    void resizeEvent(QResizeEvent *ev)override{QPlainTextEdit::resizeEvent(ev);margin.setGeometry(0,0,51,height());}
    bool eventFilter(QObject *obj,QEvent *ev)override{
        if(obj==&margin&&ev->type()==QEvent::Paint){
            QPainter p(&margin);p.fillRect(margin.rect(),QColor("#1f1f1f"));p.setFont(font());
            for(auto b=firstVisibleBlock();b.isValid();b=b.next()){
                int top=blockBoundingGeometry(b).translated(contentOffset()).top();if(top>height())break;
                p.setPen(b.blockNumber()==textCursor().blockNumber()?mint:QColor("#757575"));
                p.drawText(0,top+1,40,fontMetrics().height(),Qt::AlignRight,QString::number(b.blockNumber()+1));
            }return true;
        }return QPlainTextEdit::eventFilter(obj,ev);
    }
    void keyPressEvent(QKeyEvent *ev)override{
        if(ev->key()==Qt::Key_Tab){insertPlainText("    ");return;}
        if(ev->key()==Qt::Key_Return){
            auto ln=textCursor().block().text();int i=0;while(i<ln.size()&&ln[i].isSpace())++i;
            QPlainTextEdit::keyPressEvent(ev);insertPlainText(ln.left(i));return;
        }QPlainTextEdit::keyPressEvent(ev);
    }
};
