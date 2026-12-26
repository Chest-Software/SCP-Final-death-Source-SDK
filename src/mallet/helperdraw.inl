// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
    struct Marker{int id;float distance;QPointF center;float size;};
    QList<Marker> icons;
    QHash<B,GLuint> iconTextures;
    GLuint iconVA=0,iconVB=0;
    void releaseIcons(){
        for(auto t:std::as_const(iconTextures))glDeleteTextures(1,&t);
        if(iconVA){glDeleteVertexArrays(1,&iconVA);glDeleteBuffers(1,&iconVB);}
    }
    V shown(V p,int id)const{return e.previewing&&e.selected.contains(id)?e.preview*p:p;}
    void paintIcons(){
        icons.clear();
        if(!e.markers||!e.icon)return;
        for(int id:std::as_const(points)){
            auto &o=e.scene.objs.at(id);if(o.sprite||o.studio)continue;
            V pos=shown(o.center(),id);
            float depth=dot(pos-cam,forward());
            if(depth<=1||(!e.selected.contains(id)&&depth>1150))continue;
            bool ok;auto pt=project(pos,ok);if(!ok||!rect().contains(pt.toPoint()))continue;
            float size=qBound(13.f,10300.f/depth,27.f);
            icons.append({id,depth,pt,size});
        }
        std::sort(icons.begin(),icons.end(),[&](const Marker &a,const Marker &b){
            if(e.selected.contains(a.id)!=e.selected.contains(b.id))return e.selected.contains(a.id);
            return a.distance<b.distance;
        });
        if(icons.isEmpty())return;
        if(!iconVA){
            glGenVertexArrays(1,&iconVA);glGenBuffers(1,&iconVB);glBindVertexArray(iconVA);
            glBindBuffer(GL_ARRAY_BUFFER,iconVB);setAttributes();
        }
        glBindVertexArray(iconVA);glBindBuffer(GL_ARRAY_BUFFER,iconVB);
        glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
        shader.setUniformValue("mode",4);
        V horiz=right(),vert=cross(horiz,forward());
        if(icons.size()>160)icons.resize(160);
        for(int i=icons.size()-1;i>=0;i--){
            auto &icon=icons.at(i);auto &o=e.scene.objs.at(icon.id);
            GLuint t=iconTextures.value(o.cls);
            if(!t){
                auto img=e.icon(o).convertToFormat(QImage::Format_ARGB32);if(img.isNull())continue;
                glGenTextures(1,&t);glBindTexture(GL_TEXTURE_2D,t);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,img.width(),img.height(),0,GL_BGRA,GL_UNSIGNED_BYTE,img.constBits());
                glGenerateMipmap(GL_TEXTURE_2D);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
                iconTextures.insert(o.cls,t);
            }
            float half=icon.size*icon.distance*std::tan(34*rad)/qMax(1,height());
            V org=shown(o.center(),icon.id),a=horiz*half,b=vert*half;
            StudioVertex data[4]={{org-a-b,{},UV(0,1)},{org+a-b,{},UV(1,1)},{org-a+b,{},UV(0,0)},{org+a+b,{},UV(1,0)}};
            glBufferData(GL_ARRAY_BUFFER,sizeof(data),data,GL_STREAM_DRAW);glBindTexture(GL_TEXTURE_2D,t);
            glDrawArrays(GL_TRIANGLE_STRIP,0,4);
        }
        glDepthMask(GL_TRUE);glDisable(GL_BLEND);glEnable(GL_CULL_FACE);shader.setUniformValue("mode",0);
    }
    // A compact selection mask keeps the entire selection moving in one GPU pass.
    GLuint selectedBuffer=0,selectedTexture=0;
    QSet<int> lastSelection;
    int maskSize=-1;
    void bindSelection(){
        if(!selectedBuffer){glGenBuffers(1,&selectedBuffer);glGenTextures(1,&selectedTexture);}
        glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_BUFFER,selectedTexture);
        if(maskSize!=e.scene.objs.size()||lastSelection!=e.selected){
            maskSize=e.scene.objs.size();lastSelection=e.selected;
            B mask(qMax(1,maskSize),'\0');for(int i:e.selected)if(i>=0&&i<maskSize)mask[i]=1;
            glBindBuffer(GL_TEXTURE_BUFFER,selectedBuffer);glBufferData(GL_TEXTURE_BUFFER,mask.size(),mask.constData(),GL_DYNAMIC_DRAW);
            glTexBuffer(GL_TEXTURE_BUFFER,GL_R8UI,selectedBuffer);
        }
        shader.setUniformValue("selectionMask",1);glActiveTexture(GL_TEXTURE0);
        auto m=e.previewing?e.preview:QMatrix4x4();
        shader.setUniformValue("gesture",m);shader.setUniformValue("normalGesture",m.normalMatrix());
    }
