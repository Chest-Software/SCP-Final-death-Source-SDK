// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "model.h"
static int u16(const char *p){return qFromLittleEndian<quint16>(p);}
static unsigned u32(const char *p){return qFromLittleEndian<quint32>(p);}
struct Asset{
    QString file;
    qint64 pos=0,size=0;
    B head;
    B read(int max)const{
        QFile f(file);if(!f.open(QIODevice::ReadOnly)||!f.seek(pos))return {};
        return head+f.read(qMin<qint64>(max,size?size:f.size()));
    }
};
struct Texture{
    QImage img,normal,mrao;
    bool orm=false;
    bool test=false;
    UV size{512,512};
};
struct Materials{
    QString game;
    QHash<B,Asset> files;
    // FGD assets are editor metadata. These maps are immutable once indexing starts.
    QHash<B,B> editorModels,editorSprites;
    void readFGD(){
        QDir bin(game+"/../bin");
        QRegularExpression def(R"(^\s*@(?:PointClass|NPCClass|BaseClass|KeyFrameClass|MoveClass|FilterClass)\b([^\r\n=]*)=\s*(\w+))",
                               QRegularExpression::CaseInsensitiveOption|QRegularExpression::MultilineOption);
        QRegularExpression helper(R"fgd(\b(iconsprite|studio|lightprop)\s*\(\s*"([^"]+)"\s*\))fgd",QRegularExpression::CaseInsensitiveOption);
        QRegularExpression bases(R"(\bbase\s*\(([^)]*)\))",QRegularExpression::CaseInsensitiveOption);
        QHash<B,QList<B>> parents;
        for(QString filename:bin.entryList({"*.fgd"},QDir::Files)){
            auto data=QString::fromLocal8Bit(readFile(bin.filePath(filename)));
            auto it=def.globalMatch(data);
            while(it.hasNext()){
                auto line=it.next();B cls=line.captured(2).toLower().toUtf8();
                QString args=line.captured(1);auto base=bases.match(args);
                if(base.hasMatch())for(auto &name:base.captured(1).toLower().toUtf8().split(','))parents[cls].append(name.trimmed());
                auto match=helper.globalMatch(args);
                while(match.hasNext()){
                    auto h=match.next();B path=h.captured(2).trimmed().toLower().toUtf8().replace('\\','/');
                    if(h.captured(1).compare("iconsprite",Qt::CaseInsensitive)==0){
                        if(path.endsWith(".vmt"))path.chop(4);
                        if(!path.isEmpty())editorSprites[cls]=path;
                    }else if(path.startsWith("models/")&&path.endsWith(".mdl"))editorModels[cls]=path;
                }
            }
        }
        // Direct classes override inherited definitions. A visited set also breaks invalid cycles.
        QSet<B> visited;
        std::function<void(B)> inherit=[&](B cls){
            if(visited.contains(cls))return;
            visited.insert(cls);
            for(const auto &base:parents.value(cls)){
                inherit(base);
                if(!editorModels.contains(cls)&&editorModels.contains(base))editorModels[cls]=editorModels.value(base);
                if(!editorSprites.contains(cls)&&editorSprites.contains(base))editorSprites[cls]=editorSprites.value(base);
            }
        };
        for(auto it=parents.cbegin();it!=parents.cend();++it)inherit(it.key());
    }
    QStringList names,modelNames;
    mutable QMutex studioLock;
    mutable QHash<B,StudioPtr> cache;
    StudioPtr studio(B name,int skin,int body,B sequence={})const;
    void archive(QString file){
        auto b=readFile(file);if(b.size()<28||u32(b.data())!=0x55aa1234)return;
        int start=u32(b.data()+4)==1?12:28;
        int stop=qMin<qint64>(b.size(),qint64(start)+u32(b.data()+8));
        int i=start;
        auto field=[&](){int j=b.indexOf('\0',i);if(j<0||j>=stop){i=stop;return B();}B s=b.mid(i,j-i);i=j+1;return s;};
        while(i<stop){
            B ext=field();if(ext.isEmpty())break;
            while(i<stop){
                B dir=field();if(dir.isEmpty())break;bool mdl=dir.startsWith("models/")&&(ext=="mdl"||ext=="vvd"||ext=="vtx");
                bool bridge=dir=="mallet"&&ext=="lua"&&file==QCoreApplication::applicationDirPath()+"/Mallet.vpk";
                bool take=mdl||bridge||(dir.startsWith("materials/")&&(ext=="vtf"||ext=="vmt"));
                while(i<stop){
                    B n=field();if(n.isEmpty())break;if(i+18>stop)return;
                    auto p=b.constData()+i;int pre=u16(p+4),part=u16(p+6);i+=18;
                    if(take){
                        QString src=part==0x7fff?file:file.chopped(7)+QString("%1.vpk").arg(part,3,10,QChar('0'));
                        B key=(((mdl||bridge)?dir:dir.mid(10))+"/"+n+"."+ext).toLower();
                        if(!files.contains(key))files.insert(key,{src,qint64(u32(p+8))+(part==0x7fff?stop:0),u32(p+12),b.mid(i,pre)});
                    }i+=pre;
                }
            }
        }
    }
    explicit Materials(QString root):game(root){
        archive(QCoreApplication::applicationDirPath()+"/Mallet.vpk");
        for(QString f:{"hl2_pak","hl2_textures","hl2_misc"})archive(game+"/"+f+"_dir.vpk");
        QDir dir(game+"/materials");QDirIterator it(dir.absolutePath(),{"*.vmt","*.vtf"},QDir::Files,QDirIterator::Subdirectories);
        while(it.hasNext()){QString p=it.next();files[dir.relativeFilePath(p).toLower().toUtf8()]={p};}
        for(auto i=files.cbegin();i!=files.cend();++i)if(i.key().endsWith(".vmt"))names<<QString::fromUtf8(i.key().chopped(4));
        QDirIterator models(game+"/models",{"*.mdl","*.vvd","*.vtx"},QDir::Files,QDirIterator::Subdirectories);
        while(models.hasNext()){QString p=models.next();files[QDir(game).relativeFilePath(p).toLower().toUtf8()]={p};}
        for(auto it=files.cbegin();it!=files.cend();++it)if(it.key().endsWith(".mdl"))modelNames.append(display(it.key()));
        modelNames.sort();names.sort();readFGD();
    }
    static int bytes(int w,int h,int f){
        if(f==13||f==14||f==15||f==20)return ((w+3)/4)*((h+3)/4)*(f==13||f==20?8:16);
        return w*h*((f==2||f==3)?3:4);
    }
    static QRgb color(int c){return qRgb((c>>11)*255/31,((c>>5)&63)*255/63,(c&31)*255/31);}
    static QRgb mix(QRgb a,QRgb b,int k){return qRgb((qRed(a)*k+qRed(b))/(k+1),(qGreen(a)*k+qGreen(b))/(k+1),(qBlue(a)*k+qBlue(b))/(k+1));}
    Texture load(B mat,int limit=512)const{
        Texture t;
        B info=files.value(mat+".vmt").read(65536).toLower().replace('\\','/');
        t.test=info.contains("$alphatest")||info.contains("$translucent");
        auto map=[&](B key){
            int i=info.indexOf(key);if(i<0)return QImage();
            i+=key.size();while(i<info.size()&&(uchar(info[i])<=32||info[i]=='"'))++i;
            int j=i;while(j<info.size()&&uchar(info[j])>32&&info[j]!='"')++j;
            B path=info.mid(i,j-i);if(path.isEmpty())return QImage();
            return decode(path,qMin(limit,256),{}).img;
        };
        t.normal=map("$bumpmap");if(t.normal.isNull())t.normal=map("$normalmap");
        t.mrao=map("$ormtexture");t.orm=!t.mrao.isNull();if(!t.orm)t.mrao=map("$mraotexture");
        int index=info.indexOf("$basetexture");
        if(index>=0){
            int i=index+12;while(i<info.size()&&(uchar(info[i])<=32||info[i]=='"'))++i;
            int j=i;while(j<info.size()&&uchar(info[j])>32&&info[j]!='"')++j;
            if(j>i)mat=info.mid(i,j-i);
        }
        return decode(mat,limit,t);
    }
    Texture decode(B mat,int limit,Texture t)const{
        if(!mat.endsWith(".vtf"))mat+=".vtf";
        Asset a=files.value(mat);if(a.file.isEmpty())return t;
        B h=a.read(1024);if(h.size()<64||!h.startsWith("VTF"))return t;
        auto p=h.constData();int w=u16(p+16),y=u16(p+18),f=u32(p+52),m=uchar(p[56]);
        if(!w||!y||w>16384||y>16384||!m||m>16)return t;
        t.size=UV(w,y);
        int offset=u32(p+12)+bytes(uchar(p[61]),uchar(p[62]),13);
        if(u32(p+8)>=3&&h.size()>80){
            int n=u32(p+68);for(int i=0;i<n&&88+8*i<=h.size();++i)if(p[80+i*8]==0x30)offset=u32(p+84+i*8);
        }
        if(offset<0||offset>65536)return t;
        int frames=qMax(1,u16(p+24));if(frames>512)return t;
        int level=0;while(level<m-1&&qMax(w,y)>>level>limit)++level;
        for(int k=m-1;k>level;--k)offset+=bytes(qMax(1,w>>k),qMax(1,y>>k),f)*frames;
        w=qMax(1,w>>level);y=qMax(1,y>>level);
        if(w>4096||y>4096||offset<0||offset>64*1024*1024)return t;
        int len=bytes(w,y,f);B data=a.read(offset+len);if(data.size()<offset+len)return t;
        p=data.constData()+offset;QImage im(w,y,QImage::Format_ARGB32);
        if(f==13||f==14||f==15||f==20){
            for(int j=0;j<y;j+=4)for(int i=0;i<w;i+=4){
                const uchar *alpha=reinterpret_cast<const uchar*>(p);if(f==14||f==15)p+=8;
                int c=u16(p),d=u16(p+2);QRgb r=color(c),g=color(d);
                QRgb colors[]={r,g,mix(r,g,2),mix(g,r,2)};
                if(c<=d&&(f==13||f==20)){colors[2]=mix(r,g,1);colors[3]=0;}
                unsigned bits=u32(p+4);p+=8;
                for(int v=0;v<4&&j+v<y;++v)for(int u=0;u<4&&i+u<w;++u){
                    int px=v*4+u;QRgb cc=colors[(bits>>(px*2))&3];int opacity=qAlpha(cc);
                    if(f==14)opacity=17*((alpha[px/2]>>((px%2)*4))&15);
                    if(f==15){
                        int a=alpha[0],b=alpha[1],bit=px*3,byte=2+bit/8;
                        int ci=((int(alpha[byte])|(byte==7?0:int(alpha[byte+1])<<8))>>(bit%8))&7;
                        int steps=a>b?7:5;
                        opacity=ci==0?a:ci==1?b:ci>steps?(ci==6?0:255):((steps+1-ci)*a+(ci-1)*b)/steps;
                    }
                    im.setPixel(i+u,j+v,(cc&0xffffff)|(quint32(opacity)<<24));
                }
            }
        }else if(f==0||f==2||f==3||f==12||f==16){
            bool bgr=f>=3;int stride=f==2||f==3?3:4;
            for(int j=0;j<y;++j){QRgb *line=reinterpret_cast<QRgb*>(im.scanLine(j));for(int i=0;i<w;++i,p+=stride)line[i]=qRgba(uchar(p[bgr?2:0]),uchar(p[1]),uchar(p[bgr?0:2]),f==0||f==12?uchar(p[3]):255);}
        }else return t;
        t.img=im;return t;
    }
};
