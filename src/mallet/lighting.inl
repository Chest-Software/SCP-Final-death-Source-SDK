// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
    GLuint depthFbo=0,sceneZ=0,lampZ=0;
    QSize depthSize;
    QString depthError;
    V oldLamp;
    bool lampValid=false,depthReady=false;
    QOpenGLShaderProgram depthShader;
    void releaseSurface(GPU &g){
        GLuint ids[]={g.tex,g.normal,g.mrao};glDeleteTextures(3,ids);
    }
    void bindSurface(const GPU &g){
        glActiveTexture(GL_TEXTURE4);glBindTexture(GL_TEXTURE_2D,g.normal);
        glActiveTexture(GL_TEXTURE5);glBindTexture(GL_TEXTURE_2D,g.mrao);
        shader.setUniformValue("maps",int(g.normal!=0)+(g.mrao?(g.orm?4:2):0));
        glActiveTexture(GL_TEXTURE0);
    }
    void initDepth(){
        depthReady=depthShader.addShaderFromSourceCode(QOpenGLShader::Vertex,R"gl(#version 330 core
layout(location=0) in vec3 v;layout(location=3) in float id;
uniform mat4 matrix,gesture;uniform usamplerBuffer mask;
out vec3 p;
void main(){
 p=texelFetch(mask,int(id)).r!=0u?(gesture*vec4(v,1)).xyz:v;
 gl_Position=matrix*vec4(p,1);
})gl")&&depthShader.addShaderFromSourceCode(QOpenGLShader::Fragment,R"gl(#version 330 core
in vec3 p;uniform vec3 lamp;uniform int radialDepth;
void main(){gl_FragDepth=radialDepth==1?length(p-lamp)/4096.:gl_FragCoord.z;}
)gl")&&depthShader.link();
        if(!depthReady){depthError=depthShader.log();qWarning()<<depthError;return;}
        glGenFramebuffers(1,&depthFbo);glGenTextures(1,&sceneZ);glGenTextures(1,&lampZ);
        glBindTexture(GL_TEXTURE_CUBE_MAP,lampZ);
        for(int i=0;i<6;i++)glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X+i,0,GL_DEPTH_COMPONENT24,512,512,0,GL_DEPTH_COMPONENT,GL_FLOAT,nullptr);
        glBindTexture(GL_TEXTURE_CUBE_MAP,0);
    }
    void depthPass(const QVector4D *sources,int count){
        bool shadows=depthReady&&e.lit&&castShadows&&count>0;
        bool ao=depthReady&&e.lit&&occlusion&&!e.wire;
        shader.setUniformValue("depthMap",2);shader.setUniformValue("shadowMap",3);
        shader.setUniformValue("normalMap",4);shader.setUniformValue("packedMap",5);
        shader.setUniformValue("exposure",exposure);
        shader.setUniformValue("pbr",int(pbr));
        shader.setUniformValue("hovered",hoverId);
        shader.setUniformValue("useAO",int(ao));shader.setUniformValue("useShadow",int(shadows));
        if(!ao&&!shadows)return;
        GLint viewport[4],original;glGetIntegerv(GL_VIEWPORT,viewport);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&original);
        if(viewport[2]<=0||viewport[3]<=0){shader.setUniformValue("useAO",0);shader.setUniformValue("useShadow",0);return;}
        auto params=[&](GLenum target){
            glTexParameteri(target,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(target,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            for(auto coord:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T,GL_TEXTURE_WRAP_R})glTexParameteri(target,coord,GL_CLAMP_TO_EDGE);
        };
        glBindFramebuffer(GL_FRAMEBUFFER,depthFbo);glDrawBuffer(GL_NONE);glReadBuffer(GL_NONE);
        depthShader.bind();depthShader.setUniformValue("mask",1);depthShader.setUniformValue("gesture",e.previewing?e.preview:QMatrix4x4());
        auto render=[&](GLenum target,GLuint tex,const QMatrix4x4 &matrix,bool cube){
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,target,tex,0);
            auto status=glCheckFramebufferStatus(GL_FRAMEBUFFER);
            if(status!=GL_FRAMEBUFFER_COMPLETE){
                depthError=QString("FBO %1, target %2, GL %3").arg(status).arg(target).arg(glGetError());
                depthReady=false;return;
            }
            glClear(GL_DEPTH_BUFFER_BIT);depthShader.setUniformValue("matrix",matrix);depthShader.setUniformValue("radialDepth",int(cube));
            for(auto &b:std::as_const(batches)){
                if(!cube&&!b.visible)continue;
                if(toolMat(b.mat)&&!(cube&&b.mat=="tools/toolsnodraw"))continue;
                glDrawArrays(GL_TRIANGLES,b.start,b.count);
            }
        };
        if(ao){
            glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,sceneZ);
            QSize dims(viewport[2],viewport[3]);
            if(dims!=depthSize){
                depthSize=dims;params(GL_TEXTURE_2D);
                glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,dims.width(),dims.height(),0,GL_DEPTH_COMPONENT,GL_FLOAT,nullptr);
            }
            render(GL_TEXTURE_2D,sceneZ,vp,false);
        }
        if(shadows){
            V lamp=sources[0].toVector3D();
            glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_CUBE_MAP,lampZ);
            if(!lampValid||oldLamp!=lamp||e.previewing){
                params(GL_TEXTURE_CUBE_MAP);
                QMatrix4x4 proj;proj.perspective(90,1,.5f,4096);
                depthShader.setUniformValue("lamp",lamp);glViewport(0,0,512,512);
                for(int face=0;face<6;face++){
                    GLenum target=GL_TEXTURE_CUBE_MAP_POSITIVE_X+face;
                    V dir=axis(face/2)*(face%2?-1:1);
                    V up=face==2?axis(2):face==3?-axis(2):-axis(1);
                    QMatrix4x4 view;view.lookAt(lamp,lamp+dir,up);render(target,lampZ,proj*view,true);
                }
                oldLamp=lamp;lampValid=!e.previewing;
            }
        }
        glActiveTexture(GL_TEXTURE0);glBindFramebuffer(GL_FRAMEBUFFER,original);
        glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);shader.bind();
        shader.setUniformValue("inverseVP",vp.inverted());
        if(!depthReady){shader.setUniformValue("useAO",0);shader.setUniformValue("useShadow",0);}
    }
