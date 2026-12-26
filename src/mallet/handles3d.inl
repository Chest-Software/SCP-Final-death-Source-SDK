// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
    using D=SelectionDrag;
    SelectionDrag op;
    int dragAxis=-1;
    V reference;
    struct Grip{
        QPointF pt;
        D::Operation kind;
        int k;
        float sign;
        V anchor;
    };
    QList<Grip> grips()const{
        QList<Grip> out;
        if(vertexMode||!e.active()||e.tool!=Select||look||(e.selected.size()==1&&e.obj().helper()&&!visibleModel(e.obj())))return out;
        auto box=e.bounds();V center=box.center();
        bool ok;auto pt=project(center,ok);if(!ok)return out;
        if(e.handles==Handles::Turn){
            pt=project(e.anchor(),ok);if(!ok)return out;
            float radius=48.f;
            for(int i:{-1,1})for(int j:{-1,1})
                out.append({pt+QPointF(i*radius,j*radius),D::Turn,2,1,e.anchor()});
            return out;
        }
        if(e.resizable())for(int k=0;k<3;k++)for(int sign:{-1,1}){
            V face=center+axis(k)*(sign*.5f*box.size()[k]);
            auto at=project(face,ok);if(!ok)continue;
            auto v=at-pt;float len=std::hypot(v.x(),v.y());if(len<.1f)continue;
            at=pt+v*(qMax(57.f,len+9)/len);
            out.append({at,e.handles==Handles::Size?D::Stretch:D::Shear,k,float(sign),face});
        }
        for(int k=0;k<3;k++){
            QPointF v=project(center+axis(k)*qMax(1.f,(center-cam).length()*.04f),ok)-pt;
            float len=std::hypot(v.x(),v.y());if(!ok||len<1)continue;
            out.append({pt+v*(34/len),D::Translate,k,1,center});
        }
        return out;
    }
    void drawHandles(QPainter &p){
        if(vertexMode||!e.active()||e.tool!=Select||look||(e.selected.size()==1&&e.obj().helper()&&!visibleModel(e.obj())))return;
        auto box=e.bounds();
        if(op.moving&&op.op!=D::None){
            badge(p,op.caption,12,height()-46);return;
        }
        bool ok;auto pt=project(e.handles==Handles::Turn?e.anchor():box.center(),ok);if(!ok)return;
        p.save();
        if(e.handles==Handles::Turn){
            p.setPen(QPen(amber,1.3,Qt::DashLine));p.setBrush(Qt::NoBrush);p.drawEllipse(pt,67.88,67.88);
            p.drawLine(pt-QPointF(6,0),pt+QPointF(6,0));p.drawLine(pt-QPointF(0,6),pt+QPointF(0,6));
        }
        for(auto g:grips()){
            auto h=g.pt;QColor fill=QLineF(h,last).length()<8?amber:mint;
            p.setPen(QPen(QColor("#161616"),1.4));p.setBrush(fill);
            if(g.kind==D::Translate){
                auto d=(h-pt)/34.,side=QPointF(-d.y(),d.x());
                p.setPen(QPen(QColor(20,20,20,180),4));p.drawLine(pt,h);
                p.setPen(QPen(g.k==0?QColor("#ff877b"):g.k==1?QColor("#acdc94"):mint,2));p.drawLine(pt,h);
                p.drawPolygon(QPolygonF{h+d*3,h-d*6+side*3,h-d*6-side*3});
            }else if(g.kind==D::Turn)p.drawEllipse(h,5.5,5.5);
            else if(g.kind==D::Stretch)p.drawRect(QRectF(h-QPointF(5,5),QSizeF(10,10)));
            else p.drawPolygon(QPolygonF{h+QPointF(0,-7),h+QPointF(7,0),h+QPointF(0,7),h+QPointF(-7,0)});
        }
        p.restore();
    }
    float alongAxis(int k,QPointF pixels)const{
        bool ok;auto base=project(reference,ok);if(!ok)return 0;
        auto dir=project(reference+axis(k),ok)-base;
        float len2=QPointF::dotProduct(dir,dir);
        if(!ok||len2<.0001f)return -pixels.y()*qMax(.1f,(reference-cam).length()*1.35f/height());
        return QPointF::dotProduct(pixels,dir)/len2;
    }
    void updateDrag(QMouseEvent *ev){
        if(!e.active()||op.op==D::None)return;
        last=ev->position();QPointF pixels=last-start;
        if(!op.moving&&QLineF(start,last).length()<3)return;
        float angle=0;V d;
        if(op.op==D::Turn){
            bool ok;auto center=project(op.center,ok);
            QPointF s=start-center,v=last-center;
            angle=std::atan2(s.y()*v.x()-s.x()*v.y(),QPointF::dotProduct(s,v))/rad;
        }else if(dragAxis>=0){
            int k=op.op==D::Shear?op.shearAxis:dragAxis;d=axis(k)*alongAxis(k,pixels);
        }else{
            V a=ray(start),b=ray(last);
            float dz=reference.z()-cam.z();
            if(std::abs(a.z())>.18f&&std::abs(b.z())>.14f&&a.z()*b.z()>0){
                d=b*(dz/b.z())-a*(dz/a.z());d.setZ(0);
            }else{
                V h=forward();h.setZ(0);h.normalize();
                float k=qMax(.1f,(reference-cam).length()*1.35f/height());
                d=(right()*float(pixels.x())-h*float(pixels.y()))*k;
            }
        }
        op.update(e,d,ev->modifiers()&Qt::AltModifier,angle);
        e.pointer(e.preview*op.box.center());
    }
    bool flightShortcut(QKeyEvent *key)const{
        int k=movementKey(key);
        if(!k||(key->modifiers()&(Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier)))return false;
        if((key->modifiers()&Qt::ShiftModifier)&&!look&&(k==Qt::Key_S||k==Qt::Key_A||k==Qt::Key_E)){
            for(int held:keys)if(held!=Qt::Key_Shift)return true;
            return false;
        }
        return true;
    }
