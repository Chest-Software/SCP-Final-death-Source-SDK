// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
    bool shaping=false;
    int sideDrag=-1;
    V corner,shapeShift;
    Node pendingShape;
    Obj shapePreview;
    QList<SolidOps::Gap> gapHints;
    int gapId=-1;
    Box gapBounds;
    bool beginShape(){
        if(!vertexMode||e.tool!=Select)return false;
        int selectedVertex=-1;QList<V> pts;
        if(e.canHollow()){
            pts=SolidOps::corners(e.obj());
            float nearest=9;
            for(int i=0;i<pts.size();i++){
                bool ok;auto pt=project(pts[i],ok);
                float d=QLineF(start,pt).length();if(ok&&d<nearest){nearest=d;selectedVertex=i;}
            }
        }
        auto hit=pick(start,false);
        if(selectedVertex<0){
            if(hit.id<0){e.choose(-1);return true;}
            e.choose(hit.id,false,hit.face,true);
            if(!e.canHollow()){e.message("Нужен обычный браш мира");return true;}
            sideDrag=hit.face;corner=hit.at;
        }else{
            if(pts.size()>32){e.message("Для правки вершин выбери браш до 32 вершин");return true;}
            sideDrag=-1;corner=pts[selectedVertex];
        }
        shaping=true;shapeShift={};pendingShape={};shapePreview={};reference=corner;setCursor(Qt::ClosedHandCursor);update();return true;
    }
    void moveShape(QMouseEvent *ev){
        if(!e.canHollow()){shaping=false;return;}
        last=ev->position();QPointF delta=last-start;
        bool free=ev->modifiers()&Qt::AltModifier;
        auto fit=[&](float v){return free?v:snapped(v,e.grid);};
        V shift;
        if(sideDrag>=0){
            auto n=e.obj().faces.at(sideDrag).normal;
            bool ok;auto d=project(corner+n,ok)-start;float len=QPointF::dotProduct(d,d);
            float amount=ok&&len>.03f?QPointF::dotProduct(delta,d)/len:-delta.y()*(cam-corner).length()*1.35f/height();
            shift=n*fit(amount);
            if(!free&&!shift.isNull())shift=e.alignWalls(e.obj().box,shift,n,true);
        }else if(ev->modifiers()&Qt::ShiftModifier)shift.setZ(fit(alongAxis(2,delta)));
        else{
            int k=0;V dir=forward();
            for(int j=1;j<3;j++)if(qAbs(dir[j])>qAbs(dir[k]))k=j;
            V r=ray(last),r0=ray(start);
            if(qAbs(r[k])<.001f||qAbs(r0[k])<.001f)return;
            shift=(r/r[k]-r0/r0[k])*(corner[k]-cam[k]);
            if(!free)shift=snap(shift,e.grid);
        }
        if(shift==shapeShift)return;
        shapeShift=shift;shapePreview={};
        pendingShape=SolidOps::reshape(e.obj(),e.node(),sideDrag,corner,shift);
        if(!pendingShape.kind.isEmpty()){shapePreview.build(pendingShape,{});shapePreview.child=e.obj().child;}
        update();
    }
    void drawEditing(QPainter &p){
        p.save();
        if(hoverId>=0&&hoverId<e.scene.objs.size()&&!e.selected.contains(hoverId)&&!look){
            auto &o=e.scene.objs.at(hoverId);
            p.setPen(QPen(QColor("#73dafa"),1.4));p.setBrush(Qt::NoBrush);
            if(o.point){bool ok;auto pt=project(o.center(),ok);if(ok)p.drawEllipse(pt,15,15);}
            else for(auto &f:o.faces){
                if(dot(f.normal,cam)-f.d<=0)continue;
                QPolygonF poly;bool ok=false;
                for(auto v:f.poly){poly<<project(v,ok);if(!ok)break;}
                if(ok)p.drawPolygon(poly);
            }
        }
        if(vertexMode&&e.tool==Select&&!look){
            badge(p,"Вершины и грани    ·    Shift: Z    ·    Alt: без сетки    ·    Shift+V: выход",12,height()-42);
            if(e.canHollow()){
                bool valid=shaping&&!pendingShape.kind.isEmpty();
                const auto &obj=valid?shapePreview:e.obj();
                if(valid){
                    p.setPen(QPen(QColor("#5affc6"),2));p.setBrush(Qt::NoBrush);
                    for(auto &f:obj.faces){
                        QPolygonF poly;bool ok=false;for(auto v:f.poly){poly<<project(v,ok);if(!ok)break;}
                        if(ok)p.drawPolygon(poly);
                    }
                }
                for(auto v:SolidOps::corners(obj)){
                    bool ok;auto pt=project(v,ok);if(!ok)continue;
                    p.setPen(QPen(Qt::black,1));p.setBrush(QLineF(pt,last).length()<9?QColor("#ffc245"):QColor("#64e1ff"));
                    p.drawEllipse(pt,5,5);
                }
                if(shaping&&!shapeShift.isNull())badge(p,valid?"Δ "+display(str(shapeShift)):"Недопустимая форма",12,51);
            }
        }
        if(gapWarnings&&e.canHollow()&&SolidOps::rect(e.obj())&&!look){
            Box box=e.obj().box;
            if(e.previewing){
                if(e.preview(0,1)||e.preview(0,2)||e.preview(1,0)||e.preview(1,2)||e.preview(2,0)||e.preview(2,1)){p.restore();return;}
                box.lo=e.preview*box.lo;box.hi=e.preview*box.hi;
            }else if(shaping){
                if(!SolidOps::rect(shapePreview)){p.restore();return;}
                box=shapePreview.box;
            }
            if(gapId!=e.current||gapBounds.lo!=box.lo||gapBounds.hi!=box.hi){
                gapId=e.current;gapBounds=box;gapHints=SolidOps::gaps(e.scene,gapId,box);
            }
            for(auto &g:std::as_const(gapHints)){
                bool ok;auto pt=project((g.a+g.b)*.5f,ok);if(!ok||!rect().contains(pt.toPoint()))continue;
                p.setPen(QPen(QColor("#ff6857"),2));p.setBrush(Qt::NoBrush);p.drawEllipse(pt,8,8);
                badge(p,"Зазор "+QString::number((g.a-g.b).length(),'g',3)+" · #"+display(e.scene.objs.at(g.other).id),pt.x()+10,pt.y()-13);
            }
        }
        p.restore();
    }
