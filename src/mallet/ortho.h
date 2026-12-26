// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "edit.h"
static const QColor mint("#eaeaea"),amber("#ffb762");
static void badge(QPainter &p,QString title,int left=12,int top=12){
    p.save();p.setRenderHint(QPainter::Antialiasing);
    p.setFont(QFont("Segoe UI",9,QFont::DemiBold));
    QRect rect(left,top,p.fontMetrics().horizontalAdvance(title)+22,27);
    p.setPen(QColor(99,99,99,175));p.setBrush(QColor(31,31,31,228));p.drawRoundedRect(rect,5,5);
    p.setPen(QColor("#e8e8e8"));p.drawText(rect,Qt::AlignCenter,title);p.restore();
}
class Ortho:public QWidget{
    Edit &e;
    int a,b,c;
    QString name;
    QPointF origin,start,last;
    float scale=.8f;
    bool pan=false,drag=false,marquee=false,space=false,rightPending=false;
    SelectionDrag op;
    V first,cur;
    QPixmap cache;
    QPointF planePos(V p)const{return {p[a],p[b]};}
    QPointF screen(V p)const{return {(p[a]-origin.x())*scale+width()*.5,(origin.y()-p[b])*scale+height()*.5};}
    V world(QPointF p)const{
        V v;v[a]=origin.x()+(p.x()-width()*.5)/scale;v[b]=origin.y()-(p.y()-height()*.5)/scale;
        v[c]=e.active()?e.bounds().lo[c]:0;return v;
    }
    QRectF rectOf(const Box &r)const{return QRectF(screen(r.lo),screen(r.hi)).normalized();}
    void grid(QPainter &p){
        p.fillRect(rect(),QColor("#1d1d1d"));
        int step=e.grid;while(step*scale<10)step*=2;
        QPointF z=screen(V());p.setFont(QFont("Consolas",8));
        for(int k=0;k<2;k++){
            float span=k?height():width(),base=k?z.y():z.x(),s=scale*step;
            for(int i=int(std::floor(-base/s));base+i*s<=span;i++){
                int v=qRound(base+i*s);
                p.setPen(i==0?QColor(k?"#7b4443":"#666666"):i%8==0?QColor("#3f3f3f"):QColor("#292929"));
                if(k)p.drawLine(0,v,width(),v);else p.drawLine(v,0,v,height());
                if(i%8==0){
                    p.setPen(QColor("#747474"));p.drawText(k?QPoint(5,v-4):QPoint(v+4,height()-7),QString::number((k?-1:1)*i*step));
                }
            }
        }
    }
    void drawObj(QPainter &p,const Obj &o,bool sel){
        if(!o.box.valid())return;
        auto r=rectOf(o.box);if(!r.adjusted(-6,-6,6,6).intersects(rect()))return;
        QColor col=sel?amber:o.color;
        p.setPen(QPen(col,sel?2:1));p.setBrush(Qt::NoBrush);
        if(o.studio&&!o.helper()&&e.showModels){
            p.drawRect(r);
            if(sel||r.width()>60)p.drawText(r.topLeft()+QPointF(0,-4),display(o.model.mid(o.model.lastIndexOf('/')+1)));
        }else if(o.point){
            QPointF mid=r.center();
            if(e.icon){
                auto img=e.icon(o);
                if(!img.isNull()){
                    double size=sel?24:qBound(10.f,18.f*std::sqrt(scale),25.f);
                    p.drawImage(QRectF(mid-QPointF(size*.5,size*.5),QSizeF(size,size)),img);
                }
            }
            p.setBrush(Qt::NoBrush);
            if(sel)p.drawRect(QRectF(mid-QPointF(13,13),QSizeF(26,26)));
            if(o.playerStart()&&c==2&&(sel||scale>=1.f)){
                auto dir=screen(o.position()+o.pose.mapVector(axis(0)))-screen(o.position());
                float len=std::hypot(dir.x(),dir.y());
                if(len>.00001f){
                    auto f=dir/len;QPointF w(-f.y(),f.x());
                    auto tip=mid+f*26;
                    p.setPen(QPen(sel?amber:QColor("#d9ad7b"),1.6));p.drawLine(mid+f*13,tip);
                    p.drawLine(tip,tip-f*5+w*4);p.drawLine(tip,tip-f*5-w*4);
                }
            }
            if(sel&&o.light){
                float radius=o.node(e.scene.doc).get("distance",o.node(e.scene.doc).get("_zero_percent_distance")).toFloat()*scale;
                p.setPen(QPen(amber,1,Qt::DashLine));p.drawEllipse(mid,radius,radius);
            }
            if(sel){
                p.setPen(col);p.drawText(mid+QPointF(16,-6),display(o.name.isEmpty()?o.cls:o.name));
            }
        }else if(r.width()<3&&r.height()<3)p.drawPoint(r.center());
        else{
            for(auto &f:o.faces){
                if(f.normal[c]<.001f)continue;
                QPolygonF poly;for(V v:f.poly)poly.append(screen(v));
                if(sel)p.setBrush(QColor(255,171,70,36));p.drawPolygon(poly);
            }
        }
    }
    bool visible(const Obj &o)const{
        if(o.layerHidden)return false;
        if(!o.point)return true;
        if(o.helper())return e.showHelpers;
        if(o.studio||o.sprite)return e.showModels;
        return e.markers;
    }
    int pick(QPointF p,int cycle=0)const{
        QList<QPair<float,int>> hits;
        int i=-1;
        for(auto &o:std::as_const(e.scene.objs)){
            ++i;if(o.locked||!o.box.valid()||!visible(o))continue;
            auto r=rectOf(o.box);if(!r.adjusted(-10,-10,10,10).contains(p))continue;
            float mid=QLineF(r.center(),p).length();
            if(o.point&&(!o.studio||o.helper())){if(mid<11||r.contains(p))hits.append({mid-50,i});continue;}
            if(mid<6){hits.append({mid-20,i});continue;}
            float d=qMin(qMin(qAbs(p.x()-r.left()),qAbs(p.x()-r.right())),qMin(qAbs(p.y()-r.top()),qAbs(p.y()-r.bottom())));
            if(!o.point&&r.adjusted(-5,-5,5,5).contains(p)){
                d=100;
                for(auto &face:o.faces)if(face.normal[c]>.001f){
                    auto &poly=face.poly;
                    for(int j=0;j<poly.size();++j){
                        QPointF x=screen(poly.at(j)),v=screen(poly.at((j+1)%poly.size()))-x;
                        double t=qBound(0.,QPointF::dotProduct(p-x,v)/qMax(.0001,QPointF::dotProduct(v,v)),1.);
                        d=qMin(d,float(QLineF(p,x+t*v).length()));
                    }
                }
            }
            if(d<=5)hits.append({d,i});
            else if(r.contains(p)&&(o.studio||cycle||e.selected.contains(i)||r.width()*r.height()<9000))hits.append({float(10+r.width()*r.height()),i});
        }
        std::sort(hits.begin(),hits.end());if(hits.isEmpty())return -1;
        if(cycle)for(int k=0;k<hits.size();k++)if(hits[k].second==e.current)return hits[(k+cycle+hits.size())%hits.size()].second;
        return hits.first().second;
    }
    // Choose the front-facing polygon under the cursor. Give a deliberate
    // edge/centre pick priority over a larger floor or ceiling behind it.
    QPair<int,int> pickFace(QPointF pt)const{
        int preferred=pick(pt);
        V v=world(pt);float best=-1e9f;
        QPair<int,int> hit{-1,-1};
        for(int i=0;i<e.scene.objs.size();i++){
            const auto &o=e.scene.objs.at(i);
            if(o.point||!o.box.valid()||!rectOf(o.box).adjusted(-.1,-.1,.1,.1).contains(pt))continue;
            for(int j=0;j<o.faces.size();j++){
                const auto &f=o.faces.at(j);
                if(f.normal[c]<.001f)continue;
                v[c]=(f.d-f.normal[a]*v[a]-f.normal[b]*v[b])/f.normal[c];
                if(!f.hit(v))continue;
                float score=v[c]+(i==preferred?1e6f:0.f);
                if(score>best){best=score;hit={i,j};}
            }
        }
        return hit;
    }
    using D=SelectionDrag;
    struct Grip{QPointF pt;V side;D::Operation op;Qt::CursorShape cursor;};
    QList<Grip> grips()const{
        QList<Grip> out;
        if(!e.active()||e.tool!=Select||e.displacement())return out;
        QRectF r=rectOf(e.bounds()).adjusted(-10,-10,10,10);
        if(e.handles==Handles::Turn)out.append({screen(e.anchor()),{},D::Pivot,Qt::SizeAllCursor});
        else if(!e.resizable())return out;
        for(int i=-1;i<=1;i++)for(int j=-1;j<=1;j++){
            if(!i&&!j)continue;
            bool corner=i&&j;
            auto op=D::Stretch;
            Qt::CursorShape cursor=corner?(i==j?Qt::SizeBDiagCursor:Qt::SizeFDiagCursor):(i?Qt::SizeHorCursor:Qt::SizeVerCursor);
            if(e.handles==Handles::Turn){if(!corner)continue;op=D::Turn;cursor=Qt::OpenHandCursor;}
            if(e.handles==Handles::Shear){if(corner)continue;op=D::Shear;cursor=i?Qt::SizeVerCursor:Qt::SizeHorCursor;}
            QPointF pt=r.center()+QPointF(r.width()*.5*i,-r.height()*.5*j);
            out.append({pt,axis(a)*i+axis(b)*j,op,cursor});
        }
        return out;
    }
    void handles(QPainter &p){
        if(!e.active()||e.tool!=Select)return;
        auto r=rectOf(e.bounds());
        p.save();p.setBrush(Qt::NoBrush);p.setPen(QPen(QColor(246,211,162,210),1,Qt::DashLine));p.drawRect(r);
        p.setRenderHint(QPainter::Antialiasing);
        for(auto h:grips()){
            QPointF at=h.pt;
            if(h.op==D::Pivot&&op.op==D::Pivot&&op.moving)at=screen(op.center+op.delta);
            p.setPen(QPen(QColor("#191919"),1.4));p.setBrush(QLineF(last,at).length()<=7?amber:mint);
            if(h.op==D::Turn)p.drawEllipse(at,5,5);
            else if(h.op==D::Pivot){
                p.setPen(QPen(amber,1.5));p.setBrush(QColor(26,26,26,205));p.drawEllipse(at,6,6);
                p.drawLine(at-QPointF(9,0),at+QPointF(9,0));p.drawLine(at-QPointF(0,9),at+QPointF(0,9));
            }else if(h.op==D::Shear){
                QPointF v=h.side[a]?QPointF(0,8):QPointF(8,0),w(-v.y()*.65,v.x()*.65);
                p.drawPolygon(QPolygonF{at+v,at+w,at-v,at-w});
            }else p.drawRect(QRectF(at-QPointF(4.5,4.5),QSizeF(9,9)));
        }
        p.restore();
    }
    void drawPreview(QPainter &p){
        if(e.draft.valid()){
            p.save();p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(amber,1.8));p.setBrush(QColor(255,179,93,53));
            e.draft.faces([&](V x,V y,V z,V w){
                if(cross(y-x,z-x)[c]>0)p.drawPolygon(QPolygonF{screen(x),screen(y),screen(z),screen(w)});
            });
            p.restore();
        }
        if(!e.previewing)return;
        p.setPen(QPen(mint,1.4));p.setBrush(QColor(255,255,255,16));
        for(int i:std::as_const(e.selected)){
            auto &o=e.scene.objs.at(i);
            if(o.point){
                auto r=rectOf(o.box);r.moveCenter(screen(e.preview*o.center()));p.drawRect(r);continue;
            }
            for(const auto &f:o.faces){
                if(f.normal[c]<.001f)continue;
                QPolygonF poly;for(V v:f.poly)poly.append(screen(e.preview*v));p.drawPolygon(poly);
            }
        }
    }
    void updateDrag(QPointF pt,Qt::KeyboardModifiers mods){
        last=pt;bool free=mods&Qt::AltModifier;V raw=world(pt);
        cur=e.pointer(free?raw:snap(raw,e.grid));cur[c]=first[c];
        if(drag&&!marquee&&e.building())e.previewBrush(first,cur,c,1,free);
        if(op.op!=D::None&&(op.moving||QLineF(start,pt).length()>=3)){
            V d=raw-first;d[c]=0;float deg=0;
            if(op.op==D::Turn){
                V s=first-op.center,v=raw-op.center;
                deg=std::atan2(s[a]*v[b]-s[b]*v[a],s[a]*v[a]+s[b]*v[b])/rad;
            }
            op.update(e,d,free,deg,cross(axis(a),axis(b)));
        }
        update();
    }
public:
    QList<V> leak;
    V gapAt,gapA,gapB;
    void zoomLeak(float gap){scale=qBound(.2f,qMin(width(),height())/qMax(96.f,gap*2.f),6.f);dirty();}
    void centerOn(V at){origin=planePos(at);dirty();}
    QPointF mapPoint(V v)const{return screen(v);}
    Ortho(Edit &ed,int u,int v,QString label):e(ed),a(u),b(v),c(3-u-v),name(label){
        setMinimumSize(130,100);setMouseTracking(true);setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_OpaquePaintEvent);
    }
    void dirty(){cache=QPixmap();update();}
    void frame(bool all=false){
        auto r=e.bounds(all||!e.active());origin=planePos(r.center());
        scale=qBound(.003f,.79f*qMin(width()/qMax(r.size()[a],64.f),height()/qMax(r.size()[b],64.f)),6.f);
        dirty();
    }
    void paintEvent(QPaintEvent*)override{
        if(cache.isNull()||cache.size()!=size()){
            cache=QPixmap(size());QPainter bg(&cache);bg.setRenderHint(QPainter::SmoothPixmapTransform);grid(bg);bg.setFont(QFont("Segoe UI",8));
            for(auto &o:std::as_const(e.scene.objs))if(visible(o))drawObj(bg,o,false);
        }
        QPainter p(this);p.setRenderHint(QPainter::SmoothPixmapTransform);p.drawPixmap(0,0,cache);
        for(int i:std::as_const(e.selected))drawObj(p,e.scene.objs.at(i),true);
        if(!leak.isEmpty()){
            p.save();p.setPen(QPen(QColor("#ff4545"),2.5));
            QPolygonF line;line.reserve(leak.size());
            for(auto at:leak)line.append(screen(at));
            p.drawPolyline(line);p.setBrush(QColor("#ffce52"));p.setPen(QPen(QColor("#ffce52"),3));p.drawLine(screen(gapA),screen(gapB));
            p.setBrush(Qt::NoBrush);p.drawEllipse(screen(gapAt),10,10);p.restore();
        }
        if(e.pendingPrefab&&underMouse()&&!pan){
            V at=world(mapFromGlobal(QCursor::pos()));
            if(!(QApplication::keyboardModifiers()&Qt::AltModifier))at=snap(at,e.grid);
            p.save();p.setPen(QPen(QColor("#77edcc"),1.5));p.setBrush(QColor(70,215,180,45));
            e.prefabPreview(at,[&](const Box &box){p.drawRect(rectOf(box));});
            p.restore();
        }else if(!e.pendingPrefab){handles(p);drawPreview(p);}
        if(op.moving&&op.op!=D::None)badge(p,op.caption,qBound(4,int(last.x()+16),qMax(4,width()-180)),qBound(4,int(last.y()+14),height()-33));
        if(drag){
            p.setPen(QPen(mint,1,Qt::DashLine));p.setBrush(QColor(212,212,212,26));
            if(marquee)p.drawRect(QRectF(start,last).normalized());
            else if(e.tool==Clip)p.drawLine(screen(first),screen(cur));
            else if(e.building()){
                p.drawLine(screen(first),screen(cur));
                if(e.draft.valid())badge(p,e.draft.dimensions(),qBound(4,int(last.x()+14),qMax(4,width()-180)),qBound(4,int(last.y()+14),height()-33));
            }
        }
        badge(p,name+"    ·    "+QString::number(e.grid)+" u");
        p.setBrush(Qt::NoBrush);p.setPen(hasFocus()?mint:QColor("#464646"));p.drawRect(rect().adjusted(0,0,-1,-1));
    }
    void wheelEvent(QWheelEvent *ev)override{
        if(op.op!=D::None||drag||rightPending)return;
        QPointF q=ev->position()-QPointF(width()/2.,height()/2.);q.setY(-q.y());
        float before=scale;scale=qBound(.002f,scale*float(std::pow(1.22,ev->angleDelta().y()/120.)),36.f);
        origin+=q*(1/before-1/scale);dirty();
    }
    bool cancelGesture(){
        bool was=op.cancel(e)||pan||drag||rightPending;
        if(drag&&e.building())e.finishBrush(false);
        drag=marquee=pan=rightPending=false;unsetCursor();update();return was;
    }
    void leaveEvent(QEvent *event)override{if(e.pendingPrefab){unsetCursor();update();}QWidget::leaveEvent(event);}
    void focusOutEvent(QFocusEvent*)override{space=false;cancelGesture();}
    void keyPressEvent(QKeyEvent *key)override{
        if(key->key()==Qt::Key_Space){space=true;if(!pan)setCursor(Qt::OpenHandCursor);return;}
        if(op.op!=D::None||drag||pan)return;
        if(key->key()==Qt::Key_PageDown||key->key()==Qt::Key_PageUp){
            int id=pick(last,key->key()==Qt::Key_PageDown?1:-1);if(id>=0)e.choose(id);return;
        }
        if(e.tool==Select&&e.active()){
            int k=key->key();V d=axis(a)*(int(k==Qt::Key_Right)-int(k==Qt::Key_Left))+axis(b)*(int(k==Qt::Key_Up)-int(k==Qt::Key_Down));
            if(!d.isNull()){e.move(d*((key->modifiers()&Qt::AltModifier)?1:e.grid));return;}
        }
        QWidget::keyPressEvent(key);
    }
    void keyReleaseEvent(QKeyEvent *key)override{if(key->key()==Qt::Key_Space&&!key->isAutoRepeat()){space=false;if(!pan)unsetCursor();}}
    void mousePressEvent(QMouseEvent *ev)override{
        if(pan||drag||op.op!=D::None||rightPending)return;
        setFocus();start=last=ev->position();first=cur=world(last);
        if(ev->button()==Qt::RightButton){rightPending=true;return;}
        if(ev->button()!=Qt::LeftButton||e.tool==Pan||space){pan=true;setCursor(Qt::ClosedHandCursor);return;}
        bool multi=e.multiClick||(ev->modifiers()&Qt::ControlModifier),alt=ev->modifiers()&Qt::AltModifier;
        if(e.pendingPrefab){unsetCursor();e.putPrefab(alt?first:snap(first,e.grid));return;}
        bool clone=ev->modifiers()&Qt::ShiftModifier;
        if(!multi)for(auto &h:grips())if(QLineF(h.pt,last).length()<=7){
            op.begin(e,h.op,h.op==D::Pivot,false,h.side,h.side[a]?b:a);setCursor(h.cursor);return;
        }
        if(e.tool==Paint){
            auto [i,j]=pickFace(last);e.sample(i,j);return;
        }
        int id=pick(last);
        if(e.building()||e.tool==Clip){
            if(!alt){
                auto v=snap(first,e.grid);
                if(e.building())v[c]=first[c];
                first=cur=v;
            }
            drag=true;
        }
        else if(e.tool==Entity||e.tool==Light)e.addEnt(alt?first:snap(first,e.grid));
        else{
            if(!multi&&e.active()&&rectOf(e.bounds()).contains(last)&&
               (id<0||(!alt&&QLineF(rectOf(e.bounds()).center(),last).length()<6)))id=e.current;
            if(id<0){
                if(!multi)e.choose(-1);marquee=drag=true;
            }else if(multi)e.choose(id,true);
            else{
                bool same=e.selected.contains(id);
                if(!same)e.choose(id);
                first=cur=world(last);op.begin(e,D::Translate,same&&!clone&&!alt,clone);
                setCursor(Qt::SizeAllCursor);
            }
        }
        update();
    }
    void mouseDoubleClickEvent(QMouseEvent *ev)override{mousePressEvent(ev);}
    void mouseMoveEvent(QMouseEvent *ev)override{
        if(rightPending){
            if(QLineF(start,ev->position()).length()<5)return;
            rightPending=false;pan=true;setCursor(Qt::ClosedHandCursor);
        }
        if(pan){QPointF d=ev->position()-last;origin+=QPointF(-d.x(),d.y())/scale;last=ev->position();dirty();return;}
        if(op.op!=D::None||drag){updateDrag(ev->position(),ev->modifiers());return;}
        last=ev->position();
        if(e.pendingPrefab){
            V at=world(last);e.pointer(ev->modifiers()&Qt::AltModifier?at:snap(at,e.grid));
            setCursor(Qt::CrossCursor);update();return;
        }
        e.pointer(snap(world(last),e.grid));
        if(space||e.tool==Pan){setCursor(Qt::OpenHandCursor);return;}
        auto shape=Qt::ArrowCursor;
        if(e.tool==Select&&e.active()){
            if(rectOf(e.bounds()).contains(last))shape=Qt::SizeAllCursor;
            for(auto &h:grips())if(QLineF(last,h.pt).length()<=7){shape=h.cursor;break;}
            update();
        }else if(e.tool!=Select)shape=Qt::CrossCursor;
        setCursor(shape);
    }
    void mouseReleaseEvent(QMouseEvent *ev)override{
        if(rightPending&&ev->button()==Qt::RightButton){
            rightPending=false;
            if(QLineF(start,ev->position()).length()>=5)return;
            if(e.pendingPrefab){unsetCursor();e.dropPrefab();return;}
            if(e.tool==Paint){
                auto [i,j]=pickFace(start);e.paint(i,j,ev->modifiers()&Qt::ShiftModifier);
            }else{
                int id=pick(start);
                if(id<0&&!e.active())id=pickFace(start).first;
                e.context(mapToGlobal(start.toPoint()),id);
            }
            return;
        }
        unsetCursor();if(pan){pan=false;return;}
        if(ev->button()!=Qt::LeftButton||(!drag&&op.op==D::None))return;
        updateDrag(ev->position(),ev->modifiers());
        if(op.op!=D::None){
            bool cycle=op.op==D::Translate&&!op.moving&&(ev->modifiers()&Qt::AltModifier);
            if(cycle){op.cancel(e);int id=pick(last,1);if(id>=0)e.choose(id);}
            else op.finish(e);
            return;
        }
        drag=false;bool box=marquee;marquee=false;update();
        if(!box&&e.building()){e.finishBrush(QLineF(start,last).length()>=3);return;}
        if(QLineF(start,last).length()<3)return;
        if(box){
            QRectF r=QRectF(start,last).normalized();int i=0;
            for(auto &o:std::as_const(e.scene.objs)){if(!o.locked&&visible(o)&&o.box.valid()&&r.contains(rectOf(o.box))){e.selected.insert(i);e.current=i;}++i;}
            e.resetHandles();e.face=-1;e.changed(false);return;
        }
        if(e.tool==Clip)e.split(first,cur,c);
    }
};
