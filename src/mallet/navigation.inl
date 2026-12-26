// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
    float verticalSpeed=0;
    bool onGround=false;
    QList<int> obstacles;
    struct WireLink{int from,to;QString label;};
    QList<WireLink> connections;
    void prepareScene(){
        obstacles.clear();connections.clear();QMultiHash<B,int> named;
        for(int i=0;i<e.scene.objs.size();i++){
            const auto &o=e.scene.objs.at(i);
            if(!o.hidden&&o.box.valid()){
                if(o.point){
                    if(o.cls=="prop_static"&&o.studio&&o.node(std::as_const(e.scene.doc)).get("solid")!="0")obstacles.append(i);
                }else if(o.child>=0||o.cls=="func_detail"||o.cls=="func_brush"||o.cls=="func_wall"){
                    bool solid=false;for(auto &f:o.faces)if(f.mat!="tools/toolsskip"&&f.mat!="tools/toolshint"&&f.mat!="tools/toolstrigger"&&f.mat!="tools/toolsareaportal"){solid=true;break;}
                    if(solid)obstacles.append(i);
                }
            }
            if(!o.layerHidden&&!o.name.isEmpty())named.insert(o.name.toLower(),i);
        }
        for(int i=0;i<e.scene.objs.size();i++){
            const auto &o=e.scene.objs.at(i);if(o.layerHidden||o.child>=0)continue;
            for(auto &p:o.node(std::as_const(e.scene.doc)).find("connections").kv){
                auto fields=p.val.split(p.val.contains(char(27))?char(27):',');if(fields.size()<2)continue;
                auto range=named.equal_range(fields.first().trimmed().toLower());
                for(auto it=range.first;it!=range.second;++it)
                    connections.append({i,it.value(),display(p.key+" → "+fields.at(1))});
            }
        }
    }
    void drawLinks(QPainter &p){
        if(!showLinks||walking)return;
        p.save();p.setRenderHint(QPainter::Antialiasing);
        for(auto &link:std::as_const(connections)){
            bool selected=e.selected.contains(link.from)||e.selected.contains(link.to);
            if(!selected&&!e.selected.isEmpty())continue;
            bool a,b;auto x=project(shown(e.scene.objs.at(link.from).center(),link.from),a);
            auto y=project(shown(e.scene.objs.at(link.to).center(),link.to),b);
            if(!a||!b||QLineF(x,y).length()<3)continue;
            QColor color=selected?QColor("#ffcc56"):QColor(62,215,240,155);
            p.setPen(QPen(color,selected?2:1));p.drawLine(x,y);
            auto u=(y-x)/QLineF(x,y).length();QPointF v(-u.y(),u.x()),tip=x+(y-x)*.7;
            p.drawLine(tip,tip-u*10+v*5);p.drawLine(tip,tip-u*10-v*5);
            if(selected)badge(p,link.label,(x.x()+y.x())/2,(x.y()+y.y())/2);
        }
        p.restore();
    }
    // Standing hull is 32 x 32 x 72, eye height 64. Test each convex solid
    // separately, since one func_detail can contain disconnected brushes.
    bool blocked(V eye)const{
        V center=eye-V(0,0,28),ext(16,16,36);
        for(int i:obstacles){
            auto &o=e.scene.objs.at(i);
            if(center.x()+16<=o.box.lo.x()||center.x()-16>=o.box.hi.x()||
               center.y()+16<=o.box.lo.y()||center.y()-16>=o.box.hi.y()||
               center.z()+36<=o.box.lo.z()||center.z()-36>=o.box.hi.z())continue;
            if(o.point)return true;
            int parent=-2;bool inside=false;
            for(auto &f:o.faces){
                if(f.parent!=parent){if(inside)return true;parent=f.parent;inside=true;}
                if(!inside)continue;
                V n=f.normal;
                if(dot(center,n)-f.d>=16*(qAbs(n.x())+qAbs(n.y()))+36*qAbs(n.z())-.001f)inside=false;
            }
            if(inside)return true;
        }
        return false;
    }
    void walkTick(float dt,V dir,bool jump){
        if(jump&&onGround){verticalSpeed=265;onGround=false;}
        verticalSpeed=qMax(-700.f,verticalSpeed-800*dt);
        V travel=(dir.normalized()*(keys.contains(Qt::Key_Shift)?300:180)+axis(2)*verticalSpeed)*dt;
        int count=qMax(1,int(std::ceil(travel.length()/2.f)));travel/=count;
        for(int n=0;n<count;n++){
            for(int k:{0,1,2}){
                if(qAbs(travel[k])<.00001f)continue;
                V next=cam+axis(k)*travel[k];
                if(!blocked(next)){cam=next;if(k==2)onGround=false;continue;}
                if(k==2){
                    onGround=travel[k]<0;verticalSpeed=0;
                    for(int i=0;i<8;i++){V mid=(cam+next)*.5f;if(blocked(mid))next=mid;else cam=mid;}
                    travel[k]=0;continue;
                }
                if(onGround)for(int h=1;h<=18;h++){
                    if(blocked(cam+axis(2)*h))break;
                    if(!blocked(next+axis(2)*h)){cam=next+axis(2)*h;break;}
                }
            }
        }
        if(cam.z()<-16450){cam=walkStart;verticalSpeed=0;e.message("За пределами карты. Возврат к старту прогулки");}
    }
    V walkStart;
    bool uvDragging=false;
    int uvMode=0,uvObject=-1,uvFace=-1;
    V uvAnchor;
    QVector4D uvU,uvV;
    Node uvSide;
    void uvMove(QPointF point){
        auto &o=e.scene.objs.at(uvObject);auto &face=o.faces.at(uvFace);
        uvSide=o.side(std::as_const(e.scene.doc),uvFace);
        auto pixels=point-start;
        float angle=uvMode==1?pixels.x()*.5:0;
        float factor=uvMode==2?std::exp(qBound(-4.,pixels.x()/125.,4.)):1;
        V anchor=uvAnchor;
        if(uvMode==0){
            V d=ray(point);float den=dot(d,face.normal);
            if(den<-.001f)anchor=cam+d*((face.d-dot(face.normal,cam))/den);
        }
        auto mapping=[&](B key,V before,float offset){
            V after=QQuaternion::fromAxisAndAngle(face.normal,angle).rotatedVector(before)/factor;
            float shift=dot(before,uvAnchor)+offset-dot(after,anchor);
            uvSide.set(key,"["+str(after.normalized())+" "+fmt(shift)+"] "+fmt(1.f/qMax(.00001f,after.length())));
            return QVector4D(after,shift);
        };
        uvU=mapping("uaxis",face.u,face.us);uvV=mapping("vaxis",face.v,face.vs);
        if(uvMode==1)uvSide.set("rotation",fmt(uvSide.get("rotation").toFloat()+angle));
        update();
    }
    bool intersectsView(const Box &b)const{
        if(!b.valid()||e.previewing)return true;
        for(int k=0;k<3;k++)for(int sign:{-1,1}){
            auto plane=vp.row(3)+vp.row(k)*float(sign);
            V farPoint;for(int j=0;j<3;j++)farPoint[j]=plane[j]>0?b.hi[j]:b.lo[j];
            if(dot(plane.toVector3D(),farPoint)+plane.w() < -.01f)return false;
        }
        return true;
    }
