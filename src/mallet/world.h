// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "ortho.h"
#include "studio_mesh.h"
#include <QOpenGLWidget>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>

class World: public QOpenGLWidget,protected QOpenGLFunctions_3_3_Core{
    struct Vertex{V p,n;UV tex;float id,face;};
    struct Batch{B mat;int start,count;Box bounds;bool visible=true;};
    struct GPU{GLuint tex=0,normal=0,mrao=0;bool orm=false;bool test=false;UV size{512,512};};
    struct Pick{int id=-1,face=-1;float d=90000;V at,n;};
    Edit &e;std::shared_ptr<Materials> assets;
    QOpenGLShaderProgram shader;
    GLuint vao=0,vbo=0;
    QHash<B,GPU> gpu;QList<Batch> batches;QList<int> points,lights;
    bool rebuild=true,ready=false,look=false,lockedLook=false,rightPending=false,building=false;
    V brushStart;
    int brushAxis=2,brushSign=1;
    QMatrix4x4 vp;
    QSet<int> keys;
    QPointF last,start;
    V cam{-282,34,92};
    float yaw=-6,pitch=-6;
    QTimer tick;QElapsedTimer elapsed;
    QFutureWatcher<QPair<B,Texture>> loader;
    QList<B> queue;
    bool uploadPending=false;
    QString failure;
    V forward()const{return V(cosf(yaw*rad)*cosf(pitch*rad),sinf(yaw*rad)*cosf(pitch*rad),sinf(pitch*rad));}
    V right()const{return cross(forward(),axis(2)).normalized();}
    V ray(QPointF p)const{
        float t=std::tan(34*rad);return (forward()+right()*float((2*p.x()-width())/height()*t)+cross(right(),forward())*float((height()-2*p.y())/height()*t)).normalized();
    }
    QPointF project(V p,bool &ok)const{
        QVector4D v=vp*QVector4D(p,1);ok=v.w()>1.01f;
        return {(v.x()/v.w()+1)*width()*.5,(1-v.y()/v.w())*height()*.5};
    }
    #include "props.inl"
    #include "helperdraw.inl"
    #include "handles3d.inl"
    bool skip(const Face &f)const{return toolMat(f.mat)&&!e.showTools;}
    Pick pick(QPointF p,bool entities=true)const{
        Pick hit;V d=ray(p);int i=-1;
        for(auto &o:std::as_const(e.scene.objs)){
            ++i;if(o.layerHidden||o.locked)continue;float near=hit.d;
            if(!o.box.valid()||!o.box.ray(cam,d,near))continue;
            if(o.studio){
                if(!entities||!visibleModel(o))continue;
                auto inv=o.pose.inverted();float distance=hit.d;
                if(o.studio->trace(inv*cam,inv.mapVector(d),distance))hit={i,-1,distance,cam+d*distance,axis(2)};
                continue;
            }
            if(o.point&&(!entities||!o.sprite||!e.showModels))continue;
            if(o.point){hit={i,-1,near,cam+d*near,axis(2)};continue;}
            for(int j=0;j<o.faces.size();j++){
                auto &f=o.faces[j];float den=dot(f.normal,d);if(den>=-.000001f||skip(f))continue;
                float t=(f.d-dot(f.normal,cam))/den;if(t<1||t>=hit.d)continue;
                V v=cam+d*t;if(f.hit(v))hit={i,j,t,v,f.normal};
            }
        }
        if(entities&&e.markers)for(const auto &marker:icons){
            if(!e.editable(marker.id)||QLineF(p,marker.center).length()>marker.size*.52f)continue;
            auto at=e.scene.objs.at(marker.id).center();
            float t=dot(at-cam,d);if(t>1&&t<hit.d)hit={marker.id,-1,t,at,axis(2)};
        }
        return hit;
    }
    bool onPlane(QPointF pt,V &v)const{
        V d=ray(pt);
        if(qAbs(d[brushAxis])<.0001f)return false;
        float distance=(brushStart[brushAxis]-cam[brushAxis])/d[brushAxis];
        if(distance<1||distance>60000)return false;
        v=cam+d*distance;v[brushAxis]=brushStart[brushAxis];return true;
    }
    V brushPosition(V p,bool free)const{
        if(free)return p;
        V v=snap(p,e.grid);v[brushAxis]=p[brushAxis];return v;
    }
    bool prefabTarget(QPointF pt,bool free,V &at)const{
        auto hit=pick(pt,false);
        V normal=hit.n,point=hit.at;
        if(hit.face<0){
            V dir=ray(pt);
            if(qAbs(dir.z())<.0001f)return false;
            float distance=-cam.z()/dir.z();
            if(distance<1||distance>60000)return false;
            point=cam+dir*distance;point.setZ(0);normal=axis(2);
        }
        int k=0;
        for(int i=1;i<3;i++)if(qAbs(normal[i])>qAbs(normal[k]))k=i;
        if(qAbs(normal[k])<.0001f)return false;
        at=free?point:snap(point,e.grid);
        // Align the nearest corner with the plane, including slopes and ceilings.
        V support=at;
        for(int i=0;i<3;i++)if(normal[i]<0)support[i]+=e.prefabBounds.size()[i];
        at[k]+=dot(point-support,normal)/normal[k];
        return true;
    }
    void startBrush(const Pick &hit,bool free){
        brushAxis=2;brushSign=1;brushStart={};
        V v;
        if(hit.face>=0){
            v=hit.at;
            for(int k=0;k<3;k++)if(qAbs(hit.n[k])>.9999f){
                brushAxis=k;brushSign=hit.n[k]<0?-1:1;
                // Use the supporting plane, avoiding drift from the ray intersection.
                const auto &face=e.scene.objs.at(hit.id).faces.at(hit.face);
                v[k]=0;v[k]=(face.d-dot(v,hit.n))/hit.n[k];
            }
        }else if(!onPlane(start,v)){
            e.message("Для начала стены наведи курсор на поверхность или вниз, на плоскость Z = 0");return;
        }
        brushStart=e.pointer(brushPosition(v,free));building=true;setCursor(Qt::CrossCursor);update();
    }
    bool updateBrush(QMouseEvent *ev){
        V v;last=ev->position();
        if(!onPlane(last,v)||QLineF(start,last).length()<3){e.finishBrush(false);return false;}
        V end=e.pointer(brushPosition(v,ev->modifiers()&Qt::AltModifier));
        e.previewBrush(brushStart,end,brushAxis,brushSign,ev->modifiers()&Qt::AltModifier);
        return true;
    }
    void drawConstruction(QPainter &p){
        if(!e.building()||look)return;
        p.save();
        // Clip at the camera before projecting, including walls taller than the eye.
        auto clip=[&](V a,V b){
            float da=dot(a-cam,forward()),db=dot(b-cam,forward());
            return a+(b-a)*((2.f-da)/(db-da));
        };
        auto line=[&](V a,V b){
            bool x,y;project(a,x);project(b,y);if(!x&&!y)return;
            if(!x)a=clip(a,b);if(!y)b=clip(b,a);
            p.drawLine(project(a,x),project(b,y));
        };
        if(e.scene.objs.isEmpty()){
            float step=qMax(e.grid,16);V base=snap(cam,int(step));base.setZ(0);
            for(int k=-32;k<=32;k++){
                p.setPen(QPen(QColor(160,160,160,k%4==0?64:26),1));
                for(int j:{0,1}){
                    V mid=base+axis(j)*(k*step),d=axis(1-j)*(step*32);
                    line(mid-d,mid+d);
                }
            }
        }
        if(building){
            bool ok;auto origin=project(brushStart,ok);
            p.setPen(QPen(amber,1.8));p.setBrush(QColor(255,177,73,43));
            if(ok)p.drawEllipse(origin,4,4);
            if(e.draft.valid()){
                e.draft.faces([&](V a,V b,V c,V d){
                    if(dot(cross(b-a,c-a),cam-a)<=0)return;
                    QPolygonF poly;V prev=d;
                    for(V v:{a,b,c,d}){
                        bool in=dot(v-cam,forward())>=2,was=dot(prev-cam,forward())>=2;
                        if(in!=was)poly.append(project(clip(prev,v),ok));
                        if(in)poly.append(project(v,ok));
                        prev=v;
                    }
                    if(poly.size()>=3)p.drawPolygon(poly);
                });
                badge(p,e.draft.dimensions(),qBound(4,int(last.x()+14),qMax(4,width()-182)),qBound(4,int(last.y()+12),height()-34));
            }
        }
        p.restore();
    }
    void schedule(){
        if(uploadPending||queue.isEmpty())return;
        uploadPending=true;
        B mat=queue.takeFirst();auto db=assets;
        loader.setFuture(QtConcurrent::run([db,mat]{return qMakePair(mat,db->load(mat));}));
    }
    #include "navigation.inl"
    #include "lighting.inl"
    #include "shapeview.inl"
    void mesh(){
        lampValid=false;
        QHash<B,QHash<quint64,QList<Vertex>>> groups;points.clear();lights.clear();instances.clear();helperCount=0;sprites.clear();QSet<B> needed;
        int index=-1,total=0;
        for(auto &o:std::as_const(e.scene.objs)){
            ++index;if(o.layerHidden)continue;
            if(o.light)lights.append(index);
            if(o.studio){instances.append(index);if(o.helper())helperCount++;for(auto &part:o.studio->parts)needed.insert(part.mat);continue;}
            if(o.sprite){sprites.append(index);needed.insert(o.model.chopped(4));}
            if(o.point){points.append(index);continue;}
            quint64 cell=0;
            if(e.scene.objs.size()>256&&o.box.valid())for(int k=0;k<3;k++)cell=(cell<<16)|quint16(int(std::floor(o.center()[k]/1024)));
            int fi=-1;
            for(auto &f:o.faces){
                ++fi;needed.insert(f.mat);
                auto &v=groups[f.mat][cell];auto vert=[&](V a){v.append(Vertex{a,f.normal,f.tex(a),float(index),float(fi)});++total;};
                for(int j=2;j<f.poly.size();++j){vert(f.poly[0]);vert(f.poly[j-1]);vert(f.poly[j]);}
            }
        }
        queue.clear();batches.clear();QList<Vertex> verts;verts.reserve(total);
        for(auto it=groups.constBegin();it!=groups.constEnd();++it){
            for(auto &part:it.value()){
                Batch b{it.key(),int(verts.size()),int(part.size())};
                for(auto &v:part)b.bounds.add(v.p);
                batches.append(b);verts+=part;
            }
            if(!gpu.contains(it.key()))queue.append(it.key());
        }
        for(auto &m:std::as_const(needed))if(!groups.contains(m)&&!gpu.contains(m))queue.append(m);
        for(auto it=gpu.begin();it!=gpu.end();){
            if(!needed.contains(it.key())){releaseSurface(it.value());it=gpu.erase(it);}else ++it;
        }
        glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferData(GL_ARRAY_BUFFER,verts.size()*sizeof(Vertex),verts.constData(),GL_STATIC_DRAW);
        rebuild=false;schedule();
    }
    void illumination(){
        struct Lamp{float dist;QVector4D pos,rgb,dir;};
        QList<Lamp> list;
        for(int i:std::as_const(lights)){
            auto &o=e.scene.objs.at(i);auto &n=o.node(std::as_const(e.scene.doc));
            bool dyn=o.cls=="light_dynamic",projector=o.cls=="env_projectedtexture";
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            if((dyn&&((n.get("spawnflags").toInt()&1)||n.get("powerbackup")=="1"))||n.get("StartDisabled")=="1")continue;
            // ---> Chest-Software
            auto rgb=numbers(n.get(projector?"lightcolor":"_light","255 242 212 150"));
            float radius=n.get(dyn?"distance":projector?"farz":"_zero_percent_distance").toFloat();
            if(radius<=0)radius=dyn?256:480;
            float strength=dyn?std::ldexp(1.f,qBound(-8,n.get("brightness").toInt(),10))*.22f:(rgb[3]>0?rgb[3]/88.f:1.f);
            V ang=vec(n.get("angles"));float down=n.get("pitch").isEmpty()?-ang.x():n.get("pitch").toFloat();
            V dir(cosf(down*rad)*cosf(ang.y()*rad),cosf(down*rad)*sinf(ang.y()*rad),sinf(down*rad));
            float cone=n.get(projector?"lightfov":"_cone").toFloat()*(projector?.5f:1.f);
            V xyz=shown(o.position(),i);
            float score=(xyz-cam-forward()*150).length()/radius;
            list.append({i==e.current?-1.f:score,{xyz,radius},{V(rgb[0],rgb[1],rgb[2])*strength/255.f,cone?cosf(cone*rad):-2.f},{dir,0}});
        }
        int n=qMin(24,int(list.size()));std::partial_sort(list.begin(),list.begin()+n,list.end(),[](auto &a,auto &b){return a.dist<b.dist;});
        QVector4D pos[24],rgb[24],dir[24];for(int i=0;i<n;i++){pos[i]=list[i].pos;rgb[i]=list[i].rgb;dir[i]=list[i].dir;}
        depthPass(pos,n);
        shader.setUniformValue("count",n);
        if(n){shader.setUniformValueArray("lp",pos,n);shader.setUniformValueArray("lc",rgb,n);shader.setUniformValueArray("ld",dir,n);}
    }
    void overlay(QPainter &p){
        p.setRenderHint(QPainter::Antialiasing);
        for(int i:std::as_const(e.selected)){
            auto &o=e.scene.objs.at(i);p.setPen(QPen(amber,1.4));p.setBrush(Qt::NoBrush);
            if(o.studio){
                if(!visibleModel(o))continue;
                drawBounds(p,o.box,i);
                if(o.playerStart()&&i==e.current){
                    V origin=o.position()+V(0,0,2);
                    V f=o.pose.mapVector(axis(0)).normalized(),r=o.pose.mapVector(axis(1)).normalized();
                    bool ok1,ok2;
                    auto arrow=[&](V a,V b){
                        auto x=project(shown(a,i),ok1),y=project(shown(b,i),ok2);
                        if(ok1&&ok2)p.drawLine(x,y);
                    };
                    p.setPen(QPen(amber,2));
                    arrow(origin,origin+f*36);
                    for(int s:{-1,1})arrow(origin+f*36,origin+f*29+r*(s*4));
                }
            }
            else if(o.point){
                bool ok;auto pt=project(shown(o.center(),i),ok);
                if(ok){
                    p.drawRoundedRect(QRectF(pt-QPointF(18,18),QSizeF(36,36)),4,4);
                    if(i==e.current)badge(p,display(o.name.isEmpty()?o.cls:o.name),pt.x()+23,pt.y()-14);
                }
            }
            for(int j=0;j<o.faces.size();j++){
                auto &f=o.faces[j];QPolygonF poly;bool ok=true;for(V v:f.poly){poly.append(project(shown(v,i),ok));if(!ok)break;}
                if(ok){p.setBrush(i==e.current&&j==e.face?QColor(255,168,51,50):Qt::transparent);p.drawPolygon(poly);}
            }
        }
        if(!vertexMode&&!walking)drawHandles(p);
        drawEditing(p);drawLinks(p);
        if(walking)badge(p,"Прогулка    ·    WASD    ·    Пробел: прыжок    ·    F12: выход",12,50);
        if(uvDragging)badge(p,uvMode==1?"Поворот текстуры":uvMode==2?"Масштаб текстуры":"Сдвиг текстуры",12,50);
        drawConstruction(p);
        badge(p,e.wire?"Каркас":e.lit?"Перспектива    /    Свет":"Перспектива    /    Материалы");
        if(look||(!keys.isEmpty()&&!keys.contains(Qt::Key_Shift)))badge(p,lockedLook?"WASD    ·    Q / E высота    ·    Z  вернуть мышь":"WASD    ·    Q / E высота    ·    Shift ускорение",12,height()-46);
        auto origin=QPointF(width()-49,51);
        for(int i=0;i<3;i++){
            V v=axis(i);QPointF tip=origin+QPointF(dot(right(),v),-dot(cross(right(),forward()),v))*26;
            p.setPen(QPen(i==0?QColor("#ff7777"):i==1?mint:QColor("#e3e3e3"),2));p.drawLine(origin,tip);
            p.drawText(tip+QPointF(3,-2),QString("XYZ").mid(i,1));
        }
    }
public:
    World(Edit &ed,std::shared_ptr<Materials> db):e(ed),assets(db){
        setFocusPolicy(Qt::StrongFocus);setMouseTracking(true);setMinimumSize(240,170);
        tick.setInterval(12);tick.setTimerType(Qt::PreciseTimer);
        connect(&tick,&QTimer::timeout,this,[this]{
            float dt=qMin(.05f,elapsed.restart()*.001f);
            float step=dt*(keys.contains(Qt::Key_Shift)?940:285);
            auto held=[&](int k){return keys.contains(k)||heldWalk.contains(k);};
            auto diff=[&](int a,int b){return int(held(a))-int(held(b));};
            if(walking){
                V flat=forward();flat.setZ(0);
                walkTick(dt,flat.normalized()*diff(Qt::Key_W,Qt::Key_S)+right()*diff(Qt::Key_D,Qt::Key_A),held(Qt::Key_Space));
                update();return;
            }
            V d=forward()*diff(Qt::Key_W,Qt::Key_S)+right()*diff(Qt::Key_D,Qt::Key_A)+axis(2)*(diff(Qt::Key_E,Qt::Key_Q)+int(keys.contains(Qt::Key_Space)));
            if(!d.isNull()){cam+=d.normalized()*step;update();}
        });
        connect(&loader,&QFutureWatcherBase::finished,this,[this]{
            uploadPending=false;
            auto [name,t]=loader.result();GPU g;g.size=t.size;g.test=t.test;
            if(isValid()&&!t.img.isNull()&&gpu.size()<768&&!gpu.contains(name)){
                makeCurrent();glActiveTexture(GL_TEXTURE0);
                auto upload=[&](GLuint &id,const QImage &im){
                if(im.isNull())return;
                glGenTextures(1,&id);glBindTexture(GL_TEXTURE_2D,id);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,im.width(),im.height(),0,GL_BGRA,GL_UNSIGNED_BYTE,im.constBits());
                glGenerateMipmap(GL_TEXTURE_2D);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
                };
                upload(g.tex,t.img);upload(g.normal,t.normal);upload(g.mrao,t.mrao);g.orm=t.orm;
                doneCurrent();
            }
            if(!gpu.contains(name))gpu[name]=g;update();schedule();
        });
    }
    ~World(){
        if(isValid()&&ready){makeCurrent();releaseModels();releaseIcons();
            if(selectedBuffer){glDeleteBuffers(1,&selectedBuffer);glDeleteTextures(1,&selectedTexture);}for(auto g:std::as_const(gpu))releaseSurface(g);
            glDeleteTextures(1,&sceneZ);glDeleteTextures(1,&lampZ);glDeleteFramebuffers(1,&depthFbo);depthShader.removeAllShaders();
            glDeleteBuffers(1,&vbo);glDeleteVertexArrays(1,&vao);shader.removeAllShaders();doneCurrent();}
    }
    int mouseUV=-1;
    bool walking=false,showLinks=true;
    QSet<int> heldWalk;
    void walkButton(int k,bool on){
        if(walking&&on){heldWalk.insert(k);if(!tick.isActive()){elapsed.restart();tick.start();}}
        else heldWalk.remove(k);
    }
    int culled=0;
    int linkCount()const{return connections.size();}
    bool canStand(V at)const{return !blocked(at);}
    void setWalking(bool enabled){
        cancelGesture();keys.clear();heldWalk.clear();verticalSpeed=0;walking=enabled;onGround=false;
        if(!walking){tick.stop();update();return;}
        prepareScene();
        if(blocked(cam)){
            for(auto &o:std::as_const(e.scene.objs))if(o.cls.startsWith("info_player")&&!o.hidden){
                V at=o.position()+V(0,0,64);if(!blocked(at)){cam=at;break;}
            }
        }
        if(blocked(cam)){walking=false;e.message("Камера в стене. Переместись в свободное место");return;}
        walkStart=cam;elapsed.start();tick.start();update();
    }
    bool vertexMode=false,gapWarnings=true;
    bool occlusion=true,pbr=true,castShadows=true;
    float exposure=.82f;
    int hoverId=-1;
    QString depthStatus()const{return depthError;}
    bool depthAvailable()const{return depthReady;}
    int packedCount()const{int n=0;for(auto &g:gpu)if(g.mrao)n++;return n;}
    bool isMoveKey(QKeyEvent *key)const{return flightShortcut(key);}
    QPointF mapPoint(V v)const{bool ok;return project(v,ok);}
    QPointF handlePoint(D::Operation kind,int k,int sign)const{
        for(auto g:grips())if(g.kind==kind&&g.k==k&&g.sign==sign)return g.pt;
        return QPointF(-1,-1);
    }
    int iconCount()const{return icons.size();}
    int modelCount()const{return instances.size()-helperCount;}
    int editorModelCount()const{return helperCount;}
    int editorDraws()const{return helperDraws;}
    int lightCount()const{return lights.size();}
    int spriteCount()const{return sprites.size();}
    int modelDraws()const{return drawn;}
    int toolTriangles()const{return toolsDrawn;}
    bool loaded()const{return !rebuild&&queue.isEmpty()&&!uploadPending;}
    QList<V> leak;
    V gapAt,gapA,gapB;
    QString gapCaption;
    void moveEye(V at){cam=at;update();}
    V eye()const{return cam;}
    void camera(V at,float heading,float elevation){cam=at;yaw=heading;pitch=elevation;update();}
    void dirty(){prepareScene();hoverId=gapId=-1;icons.clear();rebuild=true;update();}
    void frame(bool all=false){
        Box box=e.bounds(all||!e.active());pitch=-24;yaw=30;
        if(!all&&e.active()&&e.selected.size()==1&&e.obj().playerStart()){
            yaw=vec(e.node().get("angles")).y()+155;pitch=-9;
        }
        cam=box.center()-forward()*qMax(104.f,box.size().length()*.95f);update();
    }
    void spawn(){
        auto go=[&](const Obj &o){
            cam=o.position()+V(0,0,60);auto a=vec(o.node(std::as_const(e.scene.doc)).get("angles"));
            yaw=a.y();pitch=-a.x()-2;update();
        };
        if(e.active()&&e.obj().cls.startsWith("info_player")){go(e.obj());return;}
        for(auto &o:std::as_const(e.scene.objs))if(o.cls.startsWith("info_player")){go(o);return;}
        frame(true);
    }
    bool validScene()const{return ready&&!gpu.isEmpty();}
    int textured()const{int n=0;for(auto &g:gpu)if(g.tex)n++;return n;}
    void initializeGL()override{
        if(!initializeOpenGLFunctions()){failure="Требуется OpenGL 3.3";return;}
        const char *vert=R"gl(#version 330 core
layout(location=0) in vec3 v;layout(location=1) in vec3 norm;layout(location=2) in vec2 tex;
layout(location=3) in float id;
layout(location=4) in float sideIndex;
uniform int uvObject,uvFace;
uniform vec4 axisU,axisV;
uniform mat4 vp,pose,gesture;uniform mat3 normalGesture;uniform int mode,entityId;
uniform usamplerBuffer selectionMask;
out vec3 pos,N;out vec2 st;out float sel;flat out int objectId;
void main(){
 int ix=(mode==1||mode==2)?entityId:int(id);
 objectId=ix;sel=mode==4?0.:float(texelFetch(selectionMask,ix).r);
 pos=mode==1?(pose*vec4(v,1)).xyz:v;
 N=mode==1?normalize(mat3(pose)*norm):norm;
 if(sel>.5){pos=(gesture*vec4(pos,1)).xyz;N=normalGesture*N;}
 st=tex;
 if(mode==0&&ix==uvObject&&int(sideIndex)==uvFace)st=vec2(dot(axisU,vec4(pos,1)),dot(axisV,vec4(pos,1)));
 gl_Position=vp*vec4(pos,1);
}
)gl";
        const char *frag=R"gl(#version 330 core
in vec3 pos,N;in vec2 st;in float sel;flat in int objectId;
uniform int useAO,useShadow,maps,pbr,hovered;
uniform sampler2D depthMap,normalMap,packedMap;
uniform samplerCube shadowMap;uniform mat4 inverseVP;uniform float exposure;
uniform vec4 lp[24],lc[24],ld[24];uniform int count,lit,hasTex,cut,mode,alphaTest,helperModel;uniform vec4 tint;
uniform sampler2D surface;uniform vec2 size;uniform vec3 eye;out vec4 col;
void main(){
 if(cut==1&&pos.z>eye.z+64.) discard;
 if(mode==4){col=texture(surface,st);return;}
 if(mode==2){col=tint*texture(surface,st);return;}
 vec4 px=hasTex==1?texture(surface,mode==1?st:st/size):vec4(.54,.54,.54,1);
 if(mode==3){col=vec4(mix(tint.rgb,px.rgb,.28),tint.a);return;}
 if(alphaTest==1&&px.a<.45)discard;
 vec2 uv=mode==1?st:st/size;
 vec3 n=normalize(N),viewDir=normalize(eye-pos);
 vec3 mra=vec3(0.,.72,1.);
 if(lit==1&&pbr==1){
    if(maps>=2){mra=texture(packedMap,uv).rgb;if(maps>=4)mra=mra.bgr;}
    if((maps&1)!=0){
       vec2 a=dFdx(uv),b=dFdy(uv);vec3 x=dFdx(pos),y=dFdy(pos);
       float det=a.x*b.y-b.x*a.y;
       if(abs(det)>1e-12){
          vec3 t=normalize((x*b.y-y*a.y)*sign(det)),bit=normalize((y*a.x-x*b.x)*sign(det));
          vec3 bump=texture(normalMap,uv).rgb*2.-1.;
          n=normalize(mat3(t,bit,n)*vec3(bump.xy,max(.15,bump.z)));
       }
    }
 }
 float ao=mra.z;
 if(useAO==1){
    vec2 dims=vec2(textureSize(depthMap,0)),center=gl_FragCoord.xy/dims;
    float radius=clamp(22.*dims.y/max(1.,length(eye-pos)),3.,48.),occ=0.;
    for(int j=0;j<10;j++){
       float phi=float(j)*2.39996;vec2 q=center+vec2(cos(phi),sin(phi))*(radius*(.12+.09*float(j)))/dims;
       if(any(lessThan(q,vec2(0)))||any(greaterThan(q,vec2(1))))continue;
       vec4 w=inverseVP*vec4(q*2.-1.,texture(depthMap,q).r*2.-1.,1.);
       vec3 delta=w.xyz/w.w-pos;float len=length(delta);
       occ+=max(0.,dot(normalize(N),delta)-.35)/max(.01,len)*(1.-smoothstep(4.,38.,len));
    }
    ao*=clamp(1.-occ*.21,.28,1.);
 }
 vec3 base=pow(max(px.rgb,vec3(0)),vec3(2.2));
 vec3 L=base*(.013+.007*max(0.,n.z))*ao;
 float metal=mra.x,rough=clamp(mra.y,.18,1.),alpha=rough*rough;
 vec3 f0=mix(vec3(.04),base,metal);
 for(int i=0;i<count&&lit==1;i++){
    vec3 v=lp[i].xyz-pos;float d=length(v);if(d>lp[i].w)continue;
    v/=max(.001,d);float nl=max(dot(v,n),0.);if(nl<=0.)continue;
    float cone=lc[i].w;
    float k=cone< -1.?1.:smoothstep(cone,min(1.,cone+.14),dot(-v,ld[i].xyz));
    if(i==0&&useShadow==1&&d<4096.){
       float bias=.6+d*.006*(2.-nl);
       k*=smoothstep(-.4,.4,texture(shadowMap,-v).r*4096.-d+bias);
    }
    vec3 h=normalize(v+viewDir);float nh=max(dot(n,h),0.),nv=max(.01,dot(n,viewDir));
    float a2=alpha*alpha,den=nh*nh*(a2-1.)+1.,g=(rough+1.)*(rough+1.)*.125;
    vec3 F=f0+(1.-f0)*pow(1.-clamp(dot(viewDir,h),0.,1.),5.);
    vec3 spec=F*a2/max(.0001,4.*den*den*mix(nl,1.,g)*mix(nv,1.,g));
    float fall=1.-d/lp[i].w;
    L+=lc[i].rgb*nl*k*fall*fall*((1.-metal)*base*(1.-F)+spec)*mix(.65,1.,ao);
 }
 vec3 rgb=pow(max(vec3(0.),L*exposure/(1.+L*exposure*.38)),vec3(1./2.2));
 if(lit==0||(mode==1&&helperModel==1))rgb=px.rgb*(.87+.13*max(0.,dot(n,normalize(vec3(.35,.5,.8)))));
 if(objectId==hovered&&sel<.5)rgb=mix(rgb,vec3(.4,.83,1.),.24);
 col=vec4(mix(rgb,vec3(1.,.57,.17),.19*sel),1.);
}
)gl";
        if(!shader.addShaderFromSourceCode(QOpenGLShader::Vertex,vert)||!shader.addShaderFromSourceCode(QOpenGLShader::Fragment,frag)||!shader.link()){
            failure=shader.log();qWarning()<<failure;return;
        }
        initDepth();glGenVertexArrays(1,&vao);glGenBuffers(1,&vbo);glBindVertexArray(vao);glBindBuffer(GL_ARRAY_BUFFER,vbo);
        auto attr=[&](int i,int n,size_t off){glEnableVertexAttribArray(i);glVertexAttribPointer(i,n,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)off);};
        attr(0,3,offsetof(Vertex,p));attr(1,3,offsetof(Vertex,n));attr(2,2,offsetof(Vertex,tex));attr(3,1,offsetof(Vertex,id));attr(4,1,offsetof(Vertex,face));
        glBindVertexArray(0);ready=true;rebuild=true;
    }
    void paintGL()override{
        if(!ready){QPainter p(this);p.drawText(rect(),Qt::AlignCenter,failure);return;}
        glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);glDepthMask(GL_TRUE);glDepthFunc(GL_LESS);
        glClearColor(.115,.115,.115,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);glEnable(GL_DEPTH_TEST);
        glEnable(GL_CULL_FACE);glCullFace(GL_BACK);glActiveTexture(GL_TEXTURE0);
        QMatrix4x4 proj,view;proj.perspective(68,float(width())/qMax(1,height()),1,90000);view.lookAt(cam,cam+forward(),axis(2));vp=proj*view;
        glBindVertexArray(vao);if(rebuild)mesh();
        shader.bind();shader.setUniformValue("vp",vp);shader.setUniformValue("eye",cam);
        bindSelection();
        shader.setUniformValue("uvObject",uvDragging?uvObject:-1);shader.setUniformValue("uvFace",uvFace);
        shader.setUniformValue("axisU",uvU);shader.setUniformValue("axisV",uvV);
        culled=0;for(auto &b:batches){b.visible=intersectsView(b.bounds);if(!b.visible)++culled;}
        shader.setUniformValue("lit",int(e.lit));shader.setUniformValue("cut",int(e.cutaway));shader.setUniformValue("surface",0);
        shader.setUniformValue("mode",0);shader.setUniformValue("alphaTest",0);
        illumination();if(e.wire)glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);
        for(auto &batch:std::as_const(batches)){
            if(!batch.visible||toolMat(batch.mat))continue;
            GPU g=gpu.value(batch.mat);bindSurface(g);shader.setUniformValue("size",g.size);shader.setUniformValue("hasTex",int(g.tex!=0));
            glBindTexture(GL_TEXTURE_2D,g.tex);glDrawArrays(GL_TRIANGLES,batch.start,batch.count);
        }
        paintModels();paintTools();paintIcons();
        glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);glBindVertexArray(0);shader.release();glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);
        QPainter p(this);overlay(p);
        if(e.pendingPrefab&&underMouse()&&!look){
            V at;
            if(prefabTarget(mapFromGlobal(QCursor::pos()),QApplication::keyboardModifiers()&Qt::AltModifier,at)){
                p.save();p.setPen(QPen(QColor("#77edcc"),1.6));p.setBrush(Qt::NoBrush);
                e.prefabPreview(at,[&](const Box &box){drawBounds(p,box,-1);});
                p.restore();
            }
        }
        if(!leak.isEmpty()){
            p.setRenderHint(QPainter::Antialiasing);p.setPen(QPen(QColor("#ff4545"),2.5));
            auto segment=[&](V a,V b){
                float x=dot(a-cam,forward()),y=dot(b-cam,forward());
                if(x<2&&y<2)return;
                if(x<2)a+=(b-a)*((2-x)/(y-x));
                else if(y<2)b+=(a-b)*((2-y)/(x-y));
                bool ok;p.drawLine(project(a,ok),project(b,ok));
            };
            for(int i=1;i<leak.size();i++)segment(leak[i-1],leak[i]);
            p.setPen(QPen(QColor("#ffce52"),3));p.setBrush(Qt::NoBrush);segment(gapA,gapB);
            bool ok;auto pt=project(gapAt,ok);if(ok)p.drawEllipse(pt,10,10);
            QRect caption(12,50,qMin(width()-28,p.fontMetrics().horizontalAdvance(gapCaption)+28),32);
            p.fillRect(caption,QColor(21,21,21,224));
            p.drawText(caption,Qt::AlignCenter,p.fontMetrics().elidedText(gapCaption,Qt::ElideRight,caption.width()-16));
        }
    }
    void keyPressEvent(QKeyEvent *ev)override{
        int k=movementKey(ev);if(!k){ev->ignore();return;}keys.insert(k);ev->accept();if(!tick.isActive()){elapsed.start();tick.start();}
    }
    void keyReleaseEvent(QKeyEvent *ev)override{if(!ev->isAutoRepeat())keys.remove(movementKey(ev));if(!walking&&keys.isEmpty()){tick.stop();update();}}
    void toggleLook(){
        if(look){cancelGesture();return;}
        if(op.op!=D::None||building||rightPending)return;
        setFocus();start=mapFromGlobal(QCursor::pos());
        look=lockedLook=true;setCursor(Qt::BlankCursor);
        last=rect().center();QCursor::setPos(mapToGlobal(last.toPoint()));update();
    }
    bool cancelGesture(){
        bool was=op.cancel(e)||look||rightPending||building||shaping||uvDragging;uvDragging=false;
        shaping=false;pendingShape={};hoverId=-1;
        if(building)e.finishBrush(false);
        rightPending=building=false;
        if(look&&isActiveWindow()&&cursor().shape()==Qt::BlankCursor)QCursor::setPos(mapToGlobal(start.toPoint()));
        look=lockedLook=false;unsetCursor();update();return was;
    }
    void leaveEvent(QEvent *event)override{hoverId=-1;update();QOpenGLWidget::leaveEvent(event);}
    void focusInEvent(QFocusEvent *ev)override{QOpenGLWidget::focusInEvent(ev);if(walking&&!tick.isActive()){elapsed.restart();tick.start();}}
    void focusOutEvent(QFocusEvent*)override{keys.clear();heldWalk.clear();tick.stop();cancelGesture();}
    void wheelEvent(QWheelEvent *ev)override{if(walking||uvDragging||op.op!=D::None||building||rightPending||shaping)return;cam+=ray(ev->position())*(ev->angleDelta().y()/120.f)*40;update();}
    void mouseDoubleClickEvent(QMouseEvent *ev)override{mousePressEvent(ev);}
    void mousePressEvent(QMouseEvent *ev)override{
        if(uvDragging||op.op!=D::None||look||rightPending||building||shaping)return;
        setFocus();start=last=ev->position();
        if(walking&&ev->button()!=Qt::RightButton)return;
        if(ev->button()==Qt::RightButton){rightPending=true;return;}
        if(ev->button()==Qt::MiddleButton||e.tool==Pan){
            look=true;
            if(e.tool==Pan&&ev->button()==Qt::LeftButton){
                setCursor(Qt::BlankCursor);last=rect().center();QCursor::setPos(mapToGlobal(last.toPoint()));
            }else setCursor(Qt::ClosedHandCursor);update();return;
        }
        bool multi=e.multiClick||(ev->modifiers()&Qt::ControlModifier),clone=ev->modifiers()&Qt::ShiftModifier;
        hoverId=-1;
        if(e.pendingPrefab&&ev->button()==Qt::LeftButton){
            V at;
            if(!prefabTarget(last,ev->modifiers()&Qt::AltModifier,at)){e.message("Наведи курсор на поверхность или плоскость Z = 0");return;}
            unsetCursor();e.putPrefab(at);return;
        }
        if(ev->button()==Qt::LeftButton&&beginShape())return;
        if(!multi)for(auto g:grips())if(QLineF(g.pt,last).length()<8){
            dragAxis=g.k;reference=g.anchor;
            int along=g.k==2?(std::abs(right().x())>std::abs(right().y())?0:1):1-g.k;
            op.begin(e,g.kind,false,clone&&g.kind==D::Translate,axis(g.k)*g.sign,along);
            setCursor(Qt::ClosedHandCursor);return;
        }
        auto hit=pick(last,e.tool!=Paint&&!e.building()&&e.tool!=Light&&e.tool!=Entity);
        if(e.building()){startBrush(hit,ev->modifiers()&Qt::AltModifier);return;}
        if(e.tool==Paint){
            e.sample(hit.id,hit.face);
            if(hit.face>=0&&(mouseUV>=0||(ev->modifiers()&Qt::AltModifier))){
                uvDragging=true;uvObject=hit.id;uvFace=hit.face;uvAnchor=hit.at;
                uvMode=ev->modifiers()&Qt::AltModifier?(clone?1:multi?2:0):mouseUV;uvMove(start);
            }
            return;
        }
        if(hit.id<0){e.choose(-1);return;}
        e.pointer(hit.at);
        if(e.tool==Entity||e.tool==Light){
            V v=snap(hit.at+hit.n*(e.tool==Light?32.f:float(e.grid)),e.grid);
            if(e.tool==Entity&&hit.n.z()>.999f&&e.scene.resolver.helpers.value(e.classname.toLower())=="models/editor/playerstart.mdl")
                v.setZ(hit.at.z()+1.f);
            e.addEnt(v);return;
        }
        if(e.tool==Clip){e.message("Нарисуй линию разреза в 2D");return;}
        if(multi){e.choose(hit.id,true,hit.face);return;}
        bool same=e.selected.contains(hit.id);
        if(!same)e.choose(hit.id,false,hit.face);
        else if(e.current!=hit.id||e.face!=hit.face){e.current=hit.id;e.face=hit.face;e.changed(false);}
        reference=hit.at;dragAxis=-1;op.begin(e,D::Translate,same&&!clone,clone);setCursor(Qt::SizeAllCursor);
    }
    void mouseMoveEvent(QMouseEvent *ev)override{
        if(uvDragging){uvMove(ev->position());return;}
        if(shaping){moveShape(ev);return;}
        if(building){updateBrush(ev);return;}
        if(rightPending){
            if(QLineF(start,ev->position()).length()<5)return;
            rightPending=false;look=true;setCursor(Qt::BlankCursor);
        }
        QPointF d=ev->position()-last;last=ev->position();
        if(look){
            if(!walking&&(ev->buttons()&Qt::MiddleButton))cam+=(-right()*d.x()+axis(2)*d.y())*.55f;
            else{yaw-=d.x()*.22f;pitch=qBound(-89.f,pitch-float(d.y())*.22f,89.f);
                if(last!=QPointF(rect().center())){last=rect().center();QCursor::setPos(mapToGlobal(last.toPoint()));}
            }
            update();
        }else if(op.op!=D::None)updateDrag(ev);
        else{
            if(e.pendingPrefab){
                hoverId=-1;setCursor(Qt::CrossCursor);update();return;
            }
            bool hover=false;
            for(auto g:grips())if(QLineF(g.pt,last).length()<=8){hover=true;break;}
            bool previous=cursor().shape()==Qt::OpenHandCursor;
            if(hover)setCursor(Qt::OpenHandCursor);else if(e.building()||e.tool==Paint)setCursor(Qt::CrossCursor);else unsetCursor();
            int next=hover?-1:pick(last,e.tool!=Paint).id;
            if(previous!=hover||next!=hoverId||vertexMode){hoverId=next;update();}
        }
    }
    void mouseReleaseEvent(QMouseEvent *ev)override{
        if(lockedLook)return;
        if(uvDragging&&ev->button()==Qt::LeftButton){
            uvMove(ev->position());uvDragging=false;
            if(QLineF(start,ev->position()).length()>=2&&e.editable(uvObject)){
                e.commit([&]{e.scene.objs.at(uvObject).side(e.scene.doc,uvFace)=uvSide;});
                e.sample(uvObject,uvFace);
            }
            update();return;
        }
        if(shaping&&ev->button()==Qt::LeftButton){
            moveShape(ev);shaping=false;unsetCursor();
            if(!pendingShape.kind.isEmpty())e.applyShape(pendingShape);
            else if(!shapeShift.isNull())e.message("Изменение нарушает форму браша");
            pendingShape={};update();return;
        }
        if(rightPending&&ev->button()==Qt::RightButton){
            rightPending=false;
            if(walking||QLineF(start,ev->position()).length()>=5)return;
            if(e.pendingPrefab){unsetCursor();e.dropPrefab();return;}
            auto hit=pick(start,e.tool!=Paint);
            if(e.tool==Paint)e.paint(hit.id,hit.face,ev->modifiers()&Qt::ShiftModifier);
            else e.context(mapToGlobal(start.toPoint()),hit.id,hit.face);
            return;
        }
        if(building&&ev->button()==Qt::LeftButton){
            bool ok=updateBrush(ev);building=false;e.finishBrush(ok);return;
        }
        if(look){cancelGesture();return;}
        if(ev->button()==Qt::LeftButton&&op.op!=D::None){updateDrag(ev);op.finish(e);}
        unsetCursor();update();
    }
};
