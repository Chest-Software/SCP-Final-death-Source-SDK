// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "ortho.h"
static QIcon glyph(QString key,QColor col=QColor("#d4d4d4")){
    QPixmap pix(72,72);pix.fill(Qt::transparent);QPainter p(&pix);p.scale(3,3);p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(col,1.65,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    auto line=[&](int x,int y,int a,int b){p.drawLine(x,y,a,b);};
    auto path=[&](QPolygonF poly){p.drawPolyline(poly);};
    if(key=="stairs")path({{2,20},{2,16},{7,16},{7,12},{12,12},{12,8},{17,8},{17,4},{22,4},{22,20},{2,20}});
    if(key=="door"){path({{2,21},{5,21},{5,3},{19,3},{19,21},{22,21}});line(14,12,16,12);}
    if(key=="layers"){path({{2,7},{12,2},{22,7},{12,12},{2,7}});path({{2,12},{12,17},{22,12}});path({{2,17},{12,22},{22,17}});}
    if(key=="vertex"){line(5,6,19,6);line(5,6,5,18);line(5,18,19,18);line(19,6,19,18);p.setBrush(col);for(int x:{5,19})for(int y:{6,18})p.drawEllipse(QPoint(x,y),2,2);}
    if(key=="wire"){p.drawEllipse(2,3,6,6);p.drawEllipse(16,15,6,6);path({{8,6},{12,6},{12,18},{16,18}});}
    if(key=="link"){p.translate(12,12);p.rotate(-40);p.drawRoundedRect(QRectF(-11,-4,9,8),3,3);p.drawRoundedRect(QRectF(2,-4,9,8),3,3);line(-5,0,5,0);}
    if(key=="magnet"){path({{3,4},{3,13},{4,17},{7,20},{12,21},{17,20},{20,17},{21,13},{21,4},{15,4},{15,13},{14,15},{10,15},{9,13},{9,4},{3,4}});line(3,8,9,8);line(15,8,21,8);}
    if(key=="walk"){p.drawEllipse(11,2,4,4);path({{4,13},{7,9},{12,8},{15,12},{20,12}});path({{12,8},{10,14},{15,17},{16,22}});path({{10,14},{8,18},{4,21}});}
    if(key=="restore"){p.drawArc(3,3,18,18,165*16,305*16);path({{2,4},{3,10},{9,9}});path({{12,7},{12,12},{16,14}});}
    if(key=="check"){p.drawEllipse(3,3,18,18);path({{7,12},{11,16},{17,9}});}
    if(key=="multi"){path({{4,3},{17,10},{11,12},{8,19},{4,3}});line(17,14,17,22);line(13,18,21,18);}
    if(key=="logo"){
        p.translate(12,12);p.rotate(-40);p.translate(-12,-12);p.setPen(Qt::NoPen);p.setBrush(mint);
        p.drawRoundedRect(QRectF(2,3,20,8),1.6,1.6);p.drawRoundedRect(QRectF(10,12,4,11),1,1);
        p.setBrush(QColor("#212121"));p.drawRect(6,3,1,8);p.drawRect(17,3,1,8);
    }
    if(key=="select")path({{4,3},{20,11},{13,13},{10,21},{4,3}});
    if(key=="move"){line(2,12,22,12);line(12,2,12,22);for(int i=0;i<4;i++){path({{9,5},{12,2},{15,5}});p.translate(12,12);p.rotate(90);p.translate(-12,-12);}}
    if(key=="scale"){p.drawRect(3,12,9,9);line(9,15,20,4);path({{14,4},{20,4},{20,10}});}
    if(key=="rotate"){p.drawArc(4,4,16,16,90*16,290*16);path({{16,4},{12,4},{12,8}});}
    if(key=="box"){path({{3,7},{12,2},{21,7},{21,17},{12,22},{3,17},{3,7},{12,12},{21,7}});line(12,12,12,22);}
    if(key=="wall"){
        path({{2,7},{17,3},{22,5},{22,17},{7,21},{2,19},{2,7},{7,9},{22,5}});
        line(7,9,7,21);line(7,15,22,11);line(15,7,15,13);line(11,14,11,20);
    }
    if(key=="group"||key=="ungroup"){
        p.drawRect(5,5,8,8);p.drawRect(11,11,8,8);
        if(key=="group"){
            p.setPen(QPen(col,1.3,Qt::DashLine));p.drawRect(2,2,20,20);
        }else{
            path({{16,3},{21,3},{21,8}});path({{3,16},{3,21},{8,21}});line(16,8,21,3);line(3,21,8,16);
        }
    }
    if(key=="entity"){p.drawEllipse(8,3,8,8);p.drawArc(4,14,16,12,0,180*16);line(4,20,20,20);}
    if(key=="light"){p.drawEllipse(6,3,12,12);line(9,17,15,17);line(10,20,14,20);line(1,9,3,9);line(21,9,23,9);}
    if(key=="paint"){p.drawRoundedRect(3,3,15,7,2,2);path({{18,6},{21,6},{21,13},{11,13},{11,21}});line(9,16,9,21);}
    if(key=="clip"){path({{3,17},{3,4},{16,4}});path({{8,20},{21,20},{21,7}});line(3,21,21,3);}
    if(key=="pan"){path({{6,12},{6,6},{9,6},{9,12},{9,3},{12,3},{12,12},{12,4},{15,4},{15,12},{15,7},{18,7},{18,17},{15,21},{9,21},{2,13},{3,11},{6,14}});}
    if(key=="lua"){path({{8,6},{2,12},{8,18}});path({{16,6},{22,12},{16,18}});line(14,4,10,20);}
    if(key=="folder")path({{2,19},{2,5},{9,5},{11,8},{22,8},{22,19},{2,19}});
    if(key=="save"){path({{4,3},{16,3},{21,8},{21,21},{4,21},{4,3}});p.drawRect(8,13,9,8);line(8,7,14,7);}
    if(key=="run"){p.setBrush(col);p.drawPolygon(QPolygonF{{6,3},{21,12},{6,21}});}
    if(key=="grid"){p.drawRect(3,3,18,18);line(12,3,12,21);line(3,12,21,12);}
    if(key=="build"){path({{3,8},{8,3},{14,6},{10,10},{14,14},{18,10},{21,16},{16,21},{10,18},{3,8}});}
    if(key=="undo"||key=="redo"){if(key=="redo"){p.translate(24,0);p.scale(-1,1);}path({{8,4},{3,9},{8,14}});line(3,9,14,9);p.drawArc(9,9,11,11,-90*16,180*16);}
    if(key=="target"){p.drawEllipse(5,5,14,14);line(2,12,8,12);line(16,12,22,12);line(12,2,12,8);line(12,16,12,22);}
    p.end();return QIcon(pix);
}
static QWidget *panel(QString name="panel"){auto w=new QFrame;w->setObjectName(name);w->setFrameStyle(QFrame::NoFrame);return w;}
template<class T> static T *layout(QWidget *w,int pad=0,int gap=0){
    auto *l=new T(w);l->setContentsMargins(pad,pad,pad,pad);l->setSpacing(gap);return l;
}
static QLabel *label(QString text,QString id=""){auto w=new QLabel(text);w->setObjectName(id);return w;}
static QToolButton *btn(QString text,QString key={},QString tip={}){
    auto b=new QToolButton;b->setText(!key.isEmpty()&&!text.isEmpty()?"  "+text:text);b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    if(!key.isEmpty())b->setIcon(glyph(key));if(!tip.isEmpty())b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);b->setMinimumHeight(28);return b;
}
static const char *theme=R"css(
QWidget {color:#dcdcdc; background:#282828;selection-background-color:#5d5d5d;selection-color:#fff;}
QLabel{background:transparent}
QMainWindow, QSplitter {background:#111111}
QFrame#panel,QFrame[role="panel"] {background:#2a2a2a}
QFrame#bar,QFrame[role="bar"] {background:#2f2f2f;border-bottom:1px solid #3f3f3f}
QFrame[role="strip"] {background:#222222;border-top:1px solid #3f3f3f}
QFrame#title {background:#252525}
QFrame#quick {background:#242424;border-bottom:1px solid #121212}
QFrame#quick QToolBar {background:transparent;border:none;padding:0;spacing:3px;}
QFrame#quick QToolBar QToolButton {background:#343b3b;border:1px solid #475554;color:#d9efeb;}
QFrame#quick QToolBar QToolButton:hover {background:#405855;}
QFrame#strip QToolButton {padding:2px 4px;font-size:12px;}
QFrame#quick QToolButton {font-size:12px;padding:2px 5px;border-radius:4px;}
QFrame#quick QToolButton:checked {background:#374e4c;border-color:#527973;color:#defffa;}
QFrame#quick QToolButton:hover {background:#464646;}
QFrame#divider,QFrame[role="divider"] {background:#484848;}
QLabel#brand {font-size:20px;font-weight:700;color:#f8f8f8;letter-spacing:1px;}
QLabel#head,QLabel[role="head"] {font-weight:650;color:#c2c2c2;letter-spacing:1px;font-size:11px;}
QLabel#dim,QLabel[role="dim"] {color:#a6a6a6;font-size:12px;}
QLabel#ok,QLabel[role="ok"] {color:#dbdbdb;font-weight:600;}
QLabel#strong,QLabel[role="strong"] {color:#f1f1f1;font-size:14px;font-weight:600;}
QSplitter::handle {background:#131313}
QMenuBar {padding:3px 6px;background:#252525}
QMenuBar::item{background:transparent;padding:5px 10px;}
QMenuBar::item:selected,QMenu::item:selected{background:#424242}
QMenu{border:1px solid #484848;padding:4px}
QMenu::item{padding:6px 30px 6px 12px}
QMenu::item:disabled{color:#777}
QMenu::separator{height:1px;background:#414141;margin:5px;}
QToolButton,QPushButton {border:1px solid transparent;border-radius:4px;padding:3px 7px;background:transparent;}
QToolButton:hover,QPushButton:hover{background:#454545;border-color:#4b4b4b}
QToolButton:pressed,QPushButton:pressed {background:#555555}
QToolButton:checked{background:#4b4b4b;color:#fcfcfc;border-color:#707070}
QToolButton#main,QToolButton[role="main"] {background:#dadada;color:#1b1b1b;font-weight:650;padding:4px 11px;}
QToolButton#main:hover,QToolButton[role="main"]:hover {background:#f5f5f5}
QToolButton#tab,QToolButton[role="tab"] {border-radius:4px;font-weight:600;padding:5px 14px;color:#b7b7b7;}
QToolButton#tab:checked,QToolButton[role="tab"]:checked {background:#505050;color:#fff;border:1px solid #575757}
QToolButton#tool,QToolButton[role="tool"]{background:#373737;border:1px solid #404040}
QToolButton#tool:checked,QToolButton[role="tool"]:checked{background:#565656;border-color:#eaeaea}
QToolButton#tool:hover,QToolButton[role="tool"]:hover{background:#484848}
QPushButton,QToolButton#action,QToolButton[role="action"]{background:#3f3f3f;border:1px solid #505050;padding:4px 8px}
QPushButton:hover,QToolButton#action:hover,QToolButton[role="action"]:hover{background:#4c4c4c}
QTreeWidget,QListView,QTableView,QPlainTextEdit,QTextEdit{border:0;background:#222222;outline:0;}
QTreeWidget::item,QListView::item{padding:5px 2px;border-radius:3px;}
QTreeWidget::item:hover,QListView::item:hover{background:#373737;}
QTreeWidget::item:selected,QListView::item:selected{color:#fcfcfc;background:#494949}
QTableView{gridline-color:#373737;alternate-background-color:#272727;}
QHeaderView::section{background:#343434;color:#b0b0b0;padding:5px;border:none;}
QLineEdit,QComboBox,QSpinBox,QDoubleSpinBox {background:#1c1c1c;border:1px solid #404040;border-radius:4px;padding:4px 5px;min-height:18px;}
QComboBox {padding:4px 8px}
QComboBox QLineEdit{padding:0;border:0}
QLineEdit:focus,QComboBox:focus,QSpinBox:focus,QDoubleSpinBox:focus {border-color:#929292}
QTabWidget::pane{border:0}
QTabBar::tab{padding:6px 11px;background:#2a2a2a;color:#a6a6a6;border-bottom:2px solid transparent}
QTabBar::tab:selected{color:#ebebeb;border-bottom:2px solid #dcdcdc}
QToolButton:disabled {color:#777;}
QScrollBar:vertical{width:9px;background:#1f1f1f}
QScrollBar:horizontal{height:9px;background:#1f1f1f}
QScrollBar::handle{background:#484848;border-radius:3px;min-height:25px;min-width:25px}
QScrollBar::add-line,QScrollBar::sub-line{height:0;width:0}
QScrollBar::add-page,QScrollBar::sub-page{background:transparent}
QToolTip{color:#fff;background:#333333;padding:5px;border:1px solid #626262}
QStatusBar{background:#202020;color:#a7a7a7;}
QStatusBar::item{border:none;}
)css";
