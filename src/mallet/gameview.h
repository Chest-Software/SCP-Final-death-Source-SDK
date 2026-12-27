// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include <QtWidgets>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#pragma comment(lib,"user32.lib")

// Embed only the client we create, never an unrelated existing game.
class GameView:public QWidget{
    QWidget *host;
    QLabel *state;
    QPushButton *take,*stopBtn;
    QProcess proc;
    QTimer poll;
    QElapsedTimer age;
    HWND child=nullptr;
    bool stopping=false,grabbed=false;
    int targetWidth=960,targetHeight=540;
    struct Search {DWORD pid;HWND hwnd=nullptr;int area=0;};
    static BOOL CALLBACK visit(HWND w,LPARAM p){
        auto &s=*reinterpret_cast<Search*>(p);DWORD pid=0;GetWindowThreadProcessId(w,&pid);
        if(pid!=s.pid||GetWindow(w,GW_OWNER)||(GetWindowLongPtrW(w,GWL_STYLE)&WS_CHILD))return TRUE;
        RECT r{};GetClientRect(w,&r);
        if(r.right>=400&&r.bottom>=250&&r.right*r.bottom>s.area){
            s.area=r.right*r.bottom;s.hwnd=w;
        }
        return TRUE;
    }
    bool ours()const{
        DWORD pid=0;if(!child||!proc.processId())return false;
        GetWindowThreadProcessId(child,&pid);return pid==proc.processId();
    }
    void position(){
        if(!ours())return;
        RECT rc{};GetClientRect(HWND(host->winId()),&rc);
        if(rc.right<100||rc.bottom<100)return;
        SetWindowPos(child,HWND_TOP,0,0,rc.right,rc.bottom,SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_FRAMECHANGED);
    }
    void sync(){
        if(stopping||proc.state()!=QProcess::Running)return;
        if(!ours()){
            Search s{DWORD(proc.processId())};EnumWindows(visit,LPARAM(&s));
            if(!s.hwnd){
                if(age.elapsed()>60000){state->setText("Окно игры не найдено");stop();}
                return;
            }
            child=s.hwnd;ShowWindowAsync(child,SW_HIDE);
            auto style=GetWindowLongPtrW(child,GWL_STYLE);
            style&=~(WS_CAPTION|WS_THICKFRAME|WS_POPUP|WS_BORDER|WS_DLGFRAME|WS_VISIBLE);
            SetWindowLongPtrW(child,GWL_STYLE,style|WS_CHILD|WS_CLIPSIBLINGS|WS_CLIPCHILDREN);
            SetWindowLongPtrW(child,GWL_EXSTYLE,GetWindowLongPtrW(child,GWL_EXSTYLE)&~(WS_EX_APPWINDOW|WS_EX_TOPMOST|WS_EX_TOOLWINDOW));
            HWND container=HWND(host->winId());SetParent(child,container);
            if(GetParent(child)!=container){state->setText("Не удалось встроить окно SCP");stop();return;}
            position();take->setEnabled(true);state->setText("Клик по игре — управление    ·    F10 — вернуть мышь    ·    F11 — стоп");
        }
        if(!ours())return;
        if(GetParent(child)!=HWND(host->winId())){ShowWindowAsync(child,SW_HIDE);child=nullptr;return;}
        HWND top=HWND(window()->winId());
        bool focused=GetForegroundWindow()==top||GetForegroundWindow()==child;
        if(focused&&isVisible()){
            if(GetAsyncKeyState(VK_F10)&0x8000)release();
            if(GetAsyncKeyState(VK_F11)&0x8000)stop();
        }
    }
    void release(){
        if(!ours())return;
        HWND parent=HWND(window()->winId());
        if(GetForegroundWindow()==parent||GetForegroundWindow()==child){
            SetForegroundWindow(parent);SetFocus(parent);take->setFocus(Qt::OtherFocusReason);
        }
        grabbed=false;
    }
    void control(){
        if(!ours()||!isVisible())return;
        SetFocus(child);grabbed=true;
    }
public:
    GameView(){
        auto l=new QVBoxLayout(this);l->setContentsMargins(0,0,0,0);l->setSpacing(4);
        auto h=new QHBoxLayout;l->addLayout(h);
        state=new QLabel("F5   Собрать карту и начать тест");state->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        h->addSpacing(7);h->addWidget(state,1);
        h->addWidget(take=new QPushButton("Управлять"));h->addWidget(stopBtn=new QPushButton("Стоп  F11"));
        take->setEnabled(false);stopBtn->setEnabled(false);
        host=new QWidget;host->setAttribute(Qt::WA_NativeWindow);host->setAttribute(Qt::WA_DontCreateNativeAncestors);
        host->setStyleSheet("background:#101010;");host->installEventFilter(this);l->addWidget(host,1);
        connect(take,&QPushButton::clicked,this,[this]{control();});
        connect(stopBtn,&QPushButton::clicked,this,[this]{stop();});
        connect(&poll,&QTimer::timeout,this,[this]{sync();});
        connect(&proc,&QProcess::started,this,[this]{poll.start(12);age.start();});
        connect(&proc,&QProcess::finished,this,[this](int code,QProcess::ExitStatus){
            poll.stop();child=nullptr;take->setEnabled(false);stopBtn->setEnabled(false);
            state->setText(stopping?"Тест остановлен   ·   F3  карта":QString("Игра завершена  (%1)    F3  карта").arg(code));stopping=false;grabbed=false;
        });
        connect(&proc,&QProcess::errorOccurred,this,[this](auto err){
            if(err==QProcess::FailedToStart){state->setText("Не удалось запустить SCP");stopBtn->setEnabled(false);}
        });
    }
    bool eventFilter(QObject *obj,QEvent *ev)override{
        if(obj==host&&ev->type()==QEvent::Resize)QTimer::singleShot(0,this,[this]{position();});
        return QWidget::eventFilter(obj,ev);
    }
    bool active()const{return proc.state()!=QProcess::NotRunning;}
    bool attached()const{return ours()&&GetParent(child)==HWND(host->winId());}
    bool focusTest(){control();return GetFocus()==child;}
    void testForward(bool down){
        if(ours()&&GetFocus()==child)PostMessageW(child,down?WM_KEYDOWN:WM_KEYUP,'W',(0x11<<16)|1|(down?0:0xc0000000));
    }
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    bool launch(QString game,QString map,QString exe,bool test=false,bool lightingPreview=false){
    // ---> Chest-Software
        if(active())return false;
        host->winId();if(layout())layout()->activate();
        auto root=QFileInfo(exe).absolutePath();
        targetWidth=qBound(640,qRound(host->width()*devicePixelRatioF()),2560);
        targetHeight=qBound(400,qRound(host->height()*devicePixelRatioF()),1440);
        QStringList args{"-game",QDir::toNativeSeparators(QFileInfo(game).absoluteFilePath()),"-gamepadui","-novid","-nojoy","-windowed","-noborder","-x","-30000","-y","-30000",
            "-w",QString::number(targetWidth),"-h",QString::number(targetHeight),"-nomaster","-ip","127.0.0.1","+sv_lan","1","+maxplayers","1","+mat_queue_mode","0","+fps_max","120"};
        if(test)args<<"-insecure"<<"-port"<<"28762"<<"-condebug"<<"-nocrashdialog"<<"+gamemode"<<"campaign"<<"+volume"<<"0";
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if(lightingPreview)args<<"+scp_light_preview"<<"1";
        // ---> Chest-Software
        args<<"+map"<<map;
        proc.setWorkingDirectory(root);
        proc.setStandardOutputFile(QProcess::nullDevice());proc.setStandardErrorFile(QProcess::nullDevice());
        proc.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *p){
            p->startupInfo->dwFlags|=STARTF_USESHOWWINDOW|STARTF_USEPOSITION;
            p->startupInfo->wShowWindow=SW_HIDE;p->startupInfo->dwX=DWORD(-30000);p->startupInfo->dwY=DWORD(-30000);
        });
        grabKeyboardOff();stopping=false;stopBtn->setEnabled(true);state->setText("Запуск SCP…");
        proc.start(exe,args);return proc.waitForStarted(4000);
    }
    void grabKeyboardOff(){grabbed=false;child=nullptr;}
    void stop(){
        if(!active()||stopping)return;
        release();stopping=true;poll.stop();stopBtn->setEnabled(false);take->setEnabled(false);
        if(ours())PostMessageW(child,WM_CLOSE,0,0);else proc.terminate();
        const qint64 pid=proc.processId();
        QTimer::singleShot(4500,this,[this,pid]{if(stopping&&active()&&pid==proc.processId())proc.kill();});
    }
    void hideEvent(QHideEvent *ev)override{release();QWidget::hideEvent(ev);}
    void showEvent(QShowEvent *ev)override{QWidget::showEvent(ev);QTimer::singleShot(0,this,[this]{position();});}
    ~GameView(){
        if(active()){stop();if(!proc.waitForFinished(2800)){proc.kill();proc.waitForFinished(2000);}}
    }
};
