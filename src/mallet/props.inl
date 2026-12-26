// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
// Static studio meshes are uploaded once per model variant, independently of the VMF instances.
    struct MeshBuffers{
        GLuint vao=0,vbo=0,ibo=0;
        QList<Batch> ranges;
        StudioPtr model;
    };
    QHash<const Studio*,MeshBuffers> meshes;
    QList<int> instances,sprites;
    GLuint spriteVA=0,spriteVB=0;
    int drawn=0,toolsDrawn=0,helperCount=0,helperDraws=0;
    struct SpriteVertex{V p,n;UV uv;};
    void releaseModels(){
        for(auto &m:std::as_const(meshes)){
            glDeleteBuffers(1,&m.ibo);glDeleteBuffers(1,&m.vbo);glDeleteVertexArrays(1,&m.vao);
        }
        meshes.clear();if(spriteVA){glDeleteBuffers(1,&spriteVB);glDeleteVertexArrays(1,&spriteVA);spriteVA=0;}
    }
    void setAttributes(){
        glEnableVertexAttribArray(0);glEnableVertexAttribArray(1);glEnableVertexAttribArray(2);
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(StudioVertex),nullptr);
        glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(StudioVertex),(void*)offsetof(StudioVertex,n));
        glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(StudioVertex),(void*)offsetof(StudioVertex,uv));
    }
    void bindModel(StudioPtr s){
        MeshBuffers m;m.model=s;
        glGenVertexArrays(1,&m.vao);glBindVertexArray(m.vao);glGenBuffers(1,&m.vbo);glGenBuffers(1,&m.ibo);
        glBindBuffer(GL_ARRAY_BUFFER,m.vbo);glBufferData(GL_ARRAY_BUFFER,s->verts.size()*sizeof(StudioVertex),s->verts.constData(),GL_STATIC_DRAW);
        setAttributes();QList<quint32> indices;
        for(auto &section:s->parts){
            m.ranges.append({section.mat,int(indices.size()),int(section.indices.size())});
            indices+=section.indices;
        }
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,m.ibo);glBufferData(GL_ELEMENT_ARRAY_BUFFER,indices.size()*4,indices.constData(),GL_STATIC_DRAW);
        meshes.insert(s.get(),m);
    }
    bool inView(const Obj &o)const{
        auto center=o.center();float radius=.5f*o.box.size().length();
        QVector4D v=vp*QVector4D(center,1.f);
        if(v.w()+radius<1||v.w()-radius>5500)return false;
        return qAbs(v.x())<v.w()+radius*(1+vp.row(0).toVector3D().length())&&qAbs(v.y())<v.w()+radius*2.6f;
    }
    bool visibleModel(const Obj &o)const{
        if(!o.helper())return e.showModels;
        if(!e.showHelpers)return false;
        // A camera at a spawn point should see the room, not the inside of a helper.
        for(int k=0;k<3;k++)if(cam[k]<o.box.lo[k]-2||cam[k]>o.box.hi[k]+2)return true;
        return false;
    }
    void paintModels(){
        drawn=helperDraws=0;
        if(!e.showModels&&!e.showHelpers)return;
        glDisable(GL_CULL_FACE);shader.setUniformValue("mode",1);
        for(int idx:std::as_const(instances)){
            const auto &o=e.scene.objs.at(idx);if(!visibleModel(o)||!inView(o))continue;
            if(!meshes.contains(o.studio.get()))bindModel(o.studio);
            const auto &m=meshes.constFind(o.studio.get()).value();glBindVertexArray(m.vao);
            shader.setUniformValue("pose",o.pose);shader.setUniformValue("entityId",idx);
            shader.setUniformValue("helperModel",int(o.helper()));
            if(o.helper())helperDraws++;else drawn++;
            for(auto &b:m.ranges){
                auto tex=gpu.value(b.mat);bindSurface(tex);shader.setUniformValue("hasTex",int(tex.tex!=0));
                shader.setUniformValue("alphaTest",int(tex.test));glBindTexture(GL_TEXTURE_2D,tex.tex);
                glDrawElements(GL_TRIANGLES,b.count,GL_UNSIGNED_INT,reinterpret_cast<const void*>(quintptr(b.start)*4));
            }
        }
        shader.setUniformValue("alphaTest",0);
        if(e.showModels&&!sprites.isEmpty()){
            if(!spriteVA){
                glGenVertexArrays(1,&spriteVA);glGenBuffers(1,&spriteVB);glBindVertexArray(spriteVA);
                glBindBuffer(GL_ARRAY_BUFFER,spriteVB);setAttributes();
            }
            glBindVertexArray(spriteVA);glBindBuffer(GL_ARRAY_BUFFER,spriteVB);
            glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE);glDepthMask(GL_FALSE);
            shader.setUniformValue("mode",2);
            V x=right(),y=cross(x,forward());
            for(int idx:std::as_const(sprites)){
                const auto &o=e.scene.objs.at(idx);if(!inView(o))continue;
                const auto &n=o.node(std::as_const(e.scene.doc));auto t=gpu.value(o.model.chopped(4));if(!t.tex)continue;
                float scale=n.get("scale","0.1").toFloat();if(scale<=0)scale=.1f;
                V org=o.center(),a=x*(scale*t.size.x()*.5f),b=y*(scale*t.size.y()*.5f);
                StudioVertex data[4]={{org-a-b,{},UV(0,1)},{org+a-b,{},UV(1,1)},{org-a+b,{},UV(0,0)},{org+a+b,{},UV(1,0)}};
                glBufferData(GL_ARRAY_BUFFER,sizeof(data),data,GL_STREAM_DRAW);glBindTexture(GL_TEXTURE_2D,t.tex);
                shader.setUniformValue("entityId",idx);
                shader.setUniformValue("tint",QVector4D(vec(n.get("rendercolor","255 255 255"))/255.f,n.get("renderamt","255").toFloat()/255.f));
                glDrawArrays(GL_TRIANGLE_STRIP,0,4);
            }
            glDepthMask(GL_TRUE);glDisable(GL_BLEND);
        }
        shader.setUniformValue("mode",0);glEnable(GL_CULL_FACE);
    }
    static bool toolMat(const B &m){
        return m.startsWith("tools/")&&!m.contains("toolsblack")&&!m.contains("toolswhite");
    }
    void paintTools(){
        toolsDrawn=0;if(!e.showTools)return;
        glBindVertexArray(vao);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);glDisable(GL_CULL_FACE);shader.setUniformValue("mode",3);
        glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(-1,-1);
        for(auto &batch:std::as_const(batches)){
            auto &m=batch.mat;if(!batch.visible||!toolMat(m))continue;toolsDrawn+=batch.count/3;
            V col=m.contains("trigger")?V(.99f,.5f,.12f):m.contains("clip")?V(.92f,.27f,.43f):
                  m.contains("areaportal")?V(.23f,.84f,.59f):m.contains("nodraw")?V(.86f,.73f,.23f):V(.73f,.48f,.9f);
            auto t=gpu.value(m);shader.setUniformValue("size",t.size);shader.setUniformValue("hasTex",int(t.tex!=0));
            glBindTexture(GL_TEXTURE_2D,t.tex);
            shader.setUniformValue("tint",QVector4D(col,.28f));glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
            glDrawArrays(GL_TRIANGLES,batch.start,batch.count);
            shader.setUniformValue("tint",QVector4D(col,.57f));glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);
            glDrawArrays(GL_TRIANGLES,batch.start,batch.count);
        }
        glDisable(GL_POLYGON_OFFSET_FILL);glDisable(GL_BLEND);glEnable(GL_CULL_FACE);glDepthMask(GL_TRUE);
        shader.setUniformValue("mode",0);
    }
    void drawBounds(QPainter &p,const Box &b,int id){
        for(int k=0;k<8;++k){
            V v;for(int a=0;a<3;++a)v[a]=k&(1<<a)?b.hi[a]:b.lo[a];
            bool ok;auto pt=project(shown(v,id),ok);if(!ok)continue;
            for(int a=0;a<3;a++)if(!(k&(1<<a))){
                V end=v;end[a]=b.hi[a];auto xy=project(shown(end,id),ok);if(ok)p.drawLine(pt,xy);
            }
        }
    }
    static int movementKey(QKeyEvent *key){
        switch(key->nativeScanCode()&255){
            case 0x11:return Qt::Key_W;case 0x1e:return Qt::Key_A;case 0x1f:return Qt::Key_S;case 0x20:return Qt::Key_D;
            case 0x10:return Qt::Key_Q;case 0x12:return Qt::Key_E;
        }
        switch(key->key()){
            case 0x426:case 0x446:return Qt::Key_W;case 0x424:case 0x444:return Qt::Key_A;
            case 0x42b:case 0x44b:return Qt::Key_S;case 0x412:case 0x432:return Qt::Key_D;
            case 0x419:case 0x439:return Qt::Key_Q;case 0x423:case 0x443:return Qt::Key_E;
            case Qt::Key_W:case Qt::Key_A:case Qt::Key_S:case Qt::Key_D:case Qt::Key_Q:case Qt::Key_E:
            case Qt::Key_Shift:case Qt::Key_Space:case Qt::Key_Control:return key->key();
            default:return 0;
        }
    }
    bool event(QEvent *ev)override{
        if(ev->type()==QEvent::ShortcutOverride){
            auto *key=static_cast<QKeyEvent*>(ev);
            if(flightShortcut(key)){
                ev->accept();return true;
            }
        }
        return QOpenGLWidget::event(ev);
    }

