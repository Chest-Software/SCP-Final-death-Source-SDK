// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include <QtWidgets>
#include <QtConcurrent>
#include <array>
#include <cmath>
#include <algorithm>
#include <functional>
#include <vector>

using B=QByteArray;
using V=QVector3D;
using UV=QVector2D;
constexpr float rad=0.01745329252f;
static float dot(V a,V b){return V::dotProduct(a,b);}
static V cross(V a,V b){return V::crossProduct(a,b);}
static V axis(int k){V a;a[k]=1;return a;}
static float snapped(float a,int step){return std::round(a/step)*step;}
static V snap(V a,int s){for(int k=0;k<3;k++)a[k]=snapped(a[k],s);return a;}
static B fmt(float a){return B::number(std::abs(a)<.0001?0:a,'g',8);}
static B str(V a){return fmt(a.x())+" "+fmt(a.y())+" "+fmt(a.z());}
static B plane(V a,V b,V c){return "("+str(a)+") ("+str(b)+") ("+str(c)+")";}
static std::array<float,9> numbers(const B &s){
    std::array<float,9> v={}; int n=0; const char *p=s.constData();
    while(*p && n<9){
        if((*p>='0'&&*p<='9')||*p=='-'||*p=='.'||*p=='+'){
            char *end;float f=strtof(p,&end);
            if(end!=p){v[n++]=std::isfinite(f)?f:0;p=end;continue;}
        }++p;
    }return v;
}
static V vec(const B &s){auto v=numbers(s);return V(v[0],v[1],v[2]);}
static QString display(const B &s){return s.isValidUtf8()?QString::fromUtf8(s):QString::fromLocal8Bit(s);}
static B readFile(QString path){QFile f(path);return f.open(QIODevice::ReadOnly)?f.readAll():B();}
static bool saveFile(QString path,const B &data){
    QSaveFile f(path);return f.open(QIODevice::WriteOnly)&&f.write(data)==data.size()&&f.commit();
}
struct Pair {B key,val;bool operator==(const Pair &)const=default;};
struct Node {
    B kind;
    QList<Pair> kv;
    QList<Node> kids;
    B get(const B &key,B fallback={})const{
        for(auto &p:kv) if(p.key.compare(key,Qt::CaseInsensitive)==0)return p.val;
        return fallback;
    }
    void set(const B &key,const B &value){
        for(auto &p:kv)if(p.key.compare(key,Qt::CaseInsensitive)==0){p.val=value;return;}
        kv.append(Pair{key,value});
    }
    void drop(B key){kv.removeIf([&](auto &p){return p.key==key;});}
    int index(B k)const{
        for(int i=0;i<kids.size();++i)if(kids[i].kind==k)return i;
        return -1;
    }
    Node &child(B k){int i=index(k);if(i<0){kids.append(Node{k});i=kids.size()-1;}return kids[i];}
    const Node &find(B k)const{int i=index(k);static const Node empty{};return i<0?empty:kids[i];}
    void serialize(B &out,B indent={})const{
        B sub=indent;
        if(!kind.isEmpty()){out+=indent+kind+"\r\n"+indent+"{\r\n";sub+='\t';}
        for(auto &p:kv){out+=sub;out+='"';out+=p.key;out+="\" \"";out+=p.val;out+="\"\r\n";}
        for(auto &n:kids)n.serialize(out,sub);
        if(!kind.isEmpty())out+=indent+"}\r\n";
    }
    B data()const{B b;serialize(b);return b;}
};
// Preserve repeated keys (notably outputs), unknown subtrees, and legacy byte encodings.
struct Parser {
    const char *p,*first,*end;
    explicit Parser(const B &data):p(data.constData()),first(p),end(p+data.size()){
        if(data.startsWith("\xef\xbb\xbf")) p+=3;
    }
    [[noreturn]] void fail(){throw QString("Ошибка VMF около байта %1").arg(p-first);}
    void space(){
        while(p<end){
            if(uchar(*p)<=32){p++;continue;}
            if(*p=='/'&&p+1<end&&p[1]=='/'){while(p<end&&*p!='\n')p++;continue;}break;
        }
    }
    B token(){
        space();if(p==end)fail();
        if(*p=='"'){
            const char *s=++p;
            while(p<end && *p!='"')++p;
            if(p==end)fail();B a(s,p-s);++p;return a;
        }
        const char *s=p;while(p<end&&uchar(*p)>32&&*p!='{'&&*p!='}')++p;
        if(p==s)fail();return B(s,p-s);
    }
    Node parse(B name={},int depth=0){
        if(depth>96)fail();Node n{name};
        for(;;){
            space();if(p==end){if(depth)fail();break;}
            if(*p=='}'){if(!depth)fail();++p;break;}
            B key=token();space();
            if(p!=end&&*p=='{'){++p;n.kids.append(parse(key,depth+1));}
            else n.kv.append(Pair{key,token()});
        }return n;
    }
};
struct Box{
    V lo{1e9f,1e9f,1e9f},hi{-1e9f,-1e9f,-1e9f};
    void add(V v){for(int i=0;i<3;++i){lo[i]=qMin(lo[i],v[i]);hi[i]=qMax(hi[i],v[i]);}}
    V center()const{return (lo+hi)*.5f;}
    V size()const{return hi-lo;}
    bool valid()const{return lo.x()<=hi.x();}
    bool ray(V start,V dir,float &d)const{
        float a=0,b=d;
        for(int i=0;i<3;++i){
            if(qAbs(dir[i])<1e-7){if(start[i]<lo[i]||start[i]>hi[i])return false;continue;}
            float x=(lo[i]-start[i])/dir[i],y=(hi[i]-start[i])/dir[i];
            if(x>y)std::swap(x,y);
            a=qMax(a,x);b=qMin(b,y);if(a>b)return false;
        }d=a;return true;
    }
};
struct Face{
    QList<V> poly;
    V normal,u,v;
    float d=0,us=0,vs=0;
    B mat;
    int parent=-1,side=-1;
    UV tex(V p)const{return {dot(u,p)+us,dot(v,p)+vs};}
    bool hit(V p)const{
        for(int i=0;i<poly.size();++i)
            if(dot(cross(poly[(i+1)%poly.size()]-poly[i],p-poly[i]),normal)<-.05f)return false;
        return true;
    }
};
static V tangent(V n){return qAbs(n.z())>.7f?V(1,0,0):V(-n.y(),n.x(),0).normalized();}
static V texV(V n){return qAbs(n.z())>.7f?V(0,-1,0):V(0,0,-1);}
static void geometry(const Node &solid,int parent,QList<Face> &out,Box &box){
    QList<Face> faces;
    for(int i=0;i<solid.kids.size();++i){
        const Node &side=solid.kids[i];if(side.kind!="side")continue;
        auto t=numbers(side.get("plane"));V a(t[0],t[1],t[2]),b(t[3],t[4],t[5]),c(t[6],t[7],t[8]);
        Face f;f.normal=cross(c-a,b-a).normalized();f.d=dot(a,f.normal);
        if(f.normal.isNull())continue;
        f.parent=parent;f.side=i;f.mat=side.get("material").toLower().replace('\\','/');
        auto uv=[&](B k,V &v,float &s,V fallback){
            auto ax=numbers(side.get(k));s=ax[3];v=qAbs(ax[4])>.00001?V(ax[0],ax[1],ax[2])/ax[4]:fallback*4;
        };
        uv("uaxis",f.u,f.us,tangent(f.normal));uv("vaxis",f.v,f.vs,texV(f.normal));
        faces.append(f);
    }
    // Clip a polygon on each supporting plane by all other inward half spaces.
    if(faces.size()<4||faces.size()>512)return;
    for(auto &f:faces){
        V n=f.normal,o=n*f.d,x=cross(n,qAbs(n.z())>.7f?axis(1):axis(2)).normalized(),y=cross(n,x);
        x*=65536;y*=65536;
        QList<V> p{o-x-y,o+x-y,o+x+y,o-x+y},q;q.reserve(12);
        for(const auto &g:std::as_const(faces)){
            if(&g==&f)continue;
            q.clear();V a=p.last();float da=dot(g.normal,a)-g.d;
            for(V b:std::as_const(p)){
                float db=dot(g.normal,b)-g.d;
                if((da>.01f)!=(db>.01f))q.append(a+(b-a)*qBound(0.f,da/(da-db),1.f));
                if(db<=.01f)q.append(b);a=b;da=db;
            }
            p.swap(q);if(p.size()<3)break;
        }
        if(p.size()<3)continue;
        bool valid=true;for(V v:std::as_const(p))if(v.lengthSquared()>3e9f)valid=false;
        if(!valid)continue;
        f.poly=p;for(V v:std::as_const(p))box.add(v);out.append(f);
    }
}
struct StudioVertex {V p,n;UV uv;};
struct StudioPart {B mat;QList<quint32> indices;};
struct Studio{
    QList<StudioVertex> verts;
    QList<StudioPart> parts;
    Box box;
    // Ray in model space, preserving its parameter in world units.
    bool trace(V o,V d,float &best)const{
        bool hit=false;
        for(const auto &part:parts){
            const auto &ix=part.indices;
            for(int i=0;i+2<ix.size();i+=3){
                V a=verts[ix[i]].p,b=verts[ix[i+1]].p-a,c=verts[ix[i+2]].p-a;
                V p=cross(d,c);float det=dot(b,p);if(qAbs(det)<1e-8f)continue;
                V r=o-a;float u=dot(r,p)/det;if(u<0||u>1)continue;
                V q=cross(r,b);float v=dot(d,q)/det;if(v<0||u+v>1)continue;
                float t=dot(c,q)/det;if(t>=1&&t<best){best=t;hit=true;}
            }
        }return hit;
    }
};
using StudioPtr=std::shared_ptr<const Studio>;
struct ResolveModel{
    std::function<StudioPtr(B,int,int,B)> studio;
    QHash<B,B> helpers;
};
struct Obj{
    int root=-1,child=-1;
    Box box; QList<Face> faces;
    B cls,name,id,group,model,helperPath;
    StudioPtr studio;
    QMatrix4x4 pose;
    bool sprite=false,hidden=false,layerHidden=false,locked=false;
    bool point=false,light=false,disp=false;
    QColor color;
    V center()const{return box.center();}
    bool helper()const{return !helperPath.isEmpty();}
    bool playerStart()const{return helperPath=="models/editor/playerstart.mdl";}
    V position()const{return point&&studio?pose.column(3).toVector3D():center();}
    const Node &node(const Node &doc)const{auto &n=child<0?doc.kids[root]:doc.kids[root].kids[child];return hidden?n.kids.first():n;}
    Node &node(Node &doc)const{auto &n=child<0?doc.kids[root]:doc.kids[root].kids[child];return hidden?n.kids.first():n;}
    const Node &side(const Node &doc,int i)const{
        const auto &n=node(doc);const auto &f=faces.at(i);const auto &parent=f.parent<0?n:n.kids[f.parent];
        return (parent.kind=="hidden"?parent.kids.first():parent).kids.at(f.side);
    }
    Node &side(Node &doc,int i)const{
        auto &n=node(doc);auto &f=faces.at(i);auto &parent=f.parent<0?n:n.kids[f.parent];return (parent.kind=="hidden"?parent.kids.first():parent).kids[f.side];
    }
    void build(const Node &n,const ResolveModel &resolver){
        cls=n.get("classname","solid");id=n.get("id");name=n.get("targetname");group=n.find("editor").get("groupid");
        light=cls=="light"||cls=="light_spot"||cls=="light_dynamic"||cls=="env_projectedtexture";
        point=n.kind=="entity"&&n.index("solid")<0;
        if(point&&hidden)for(const auto &k:n.kids)if(k.kind=="hidden"&&k.index("solid")==0)point=false;
        color=QColor("#a5a5a5");
        if(point){
            V p=vec(n.get("origin")),r(6,6,6);
            model=n.get("model").toLower().replace('\\','/');
            sprite=cls.startsWith("env_sprite")&&model.endsWith(".vmt");
            if(resolver.studio){
                int skin=n.get("skin").toInt(),body=n.get("body").toInt();
                B sequence=n.get("DefaultAnim").trimmed().toLower();
                if(model.endsWith(".mdl"))studio=resolver.studio(model,skin,body,sequence);
                else if(model.isEmpty()){
                    auto path=resolver.helpers.value(cls.toLower());
                    if(!path.isEmpty()){
                        studio=resolver.studio(path,skin,body,sequence);
                        if(studio)helperPath=path;
                    }
                }
            }
            if(studio){
                V ang=vec(n.get("angles"));pose.translate(p);
                if(cls=="light_spot"&&!n.get("pitch").isEmpty())ang.setX(-n.get("pitch").toFloat());
                pose.rotate(ang.y(),0,0,1);pose.rotate(ang.x(),0,1,0);pose.rotate(ang.z(),1,0,0);
                float size=n.get("uniformscale",n.get("modelscale","1")).toFloat();
                pose.scale(size>0?size:1);
                for(int mask=0;mask<8;mask++){V pt;
                    for(int j=0;j<3;j++)pt[j]=((mask>>j)&1)?studio->box.hi[j]:studio->box.lo[j];
                    box.add(pose*pt);
                }
            }else {box.add(p-r);box.add(p+r);}
            color=light?QColor("#ffd078"):(cls.startsWith("info_player")?QColor("#e4e4e4"):cls.startsWith("npc_")?QColor("#fe9572"):QColor("#bebebe"));
        }else{
            auto process=[&](const Node &s,int i){
                geometry(s,i,faces,box);for(auto &k:s.kids)if(k.index("dispinfo")>=0)disp=true;
            };
            if(n.kind=="solid")process(n,-1);
            else {color=QColor("#c8c8c8");for(int i=0;i<n.kids.size();++i)if(n.kids[i].kind=="solid")process(n.kids[i],i);else if(hidden&&n.kids[i].kind=="hidden"&&n.kids[i].index("solid")==0)process(n.kids[i].kids.first(),i);}
        }
    }
};
struct Scene{
    ResolveModel resolver;
    bool showHidden=false;
    Node doc;
    QList<Obj> objs;
    int nextId=1;QString error;
    void index(const Scene *old=nullptr){
        objs.clear();int world=doc.index("world");
        if(world<0)throw QString("В файле нет блока world");
        QSet<B> invisible,locked;
        auto collect=[&](auto &self,const Node &parent,bool hide,bool lock)->void{
            for(auto &layer:parent.kids)if(layer.kind=="visgroup"){
                bool h=hide||layer.get("mallet_hidden")=="1",l=lock||layer.get("mallet_locked")=="1";
                if(h)invisible.insert(layer.get("visgroupid"));if(l)locked.insert(layer.get("visgroupid"));
                self(self,layer,h,l);
            }
        };
        collect(collect,doc.find("visgroups"),false,false);
        auto push=[&](int r,int c,bool hidden=false){
            Obj o;o.root=r;o.child=c;o.hidden=hidden;const auto &n=o.node(std::as_const(doc));
            if(old&&objs.size()<old->objs.size()){
                const auto &prev=old->objs[objs.size()];
                const auto &k=prev.node(old->doc);
                if(n.kids.constData()==k.kids.constData()&&n.kv.constData()==k.kv.constData()&&n.kind==k.kind){
                    objs.append(prev);objs.last().root=r;objs.last().child=c;return;
                }
            }
            o.build(n,resolver);objs.append(o);
        };
        const Node &root=doc;
        for(int i=0;i<root.kids.size();++i){
            auto &n=root.kids[i];if(i==world){for(int j=0;j<n.kids.size();++j)if(n.kids[j].kind=="solid")push(i,j);}
            else if(n.kind=="entity")push(i,-1);
        }
        if(showHidden){
            auto &w=root.kids.at(world);
            for(int j=0;j<w.kids.size();++j)if(w.kids.at(j).kind=="hidden"&&w.kids.at(j).index("solid")==0)push(world,j,true);
            for(int j=0;j<root.kids.size();++j)if(root.kids.at(j).kind=="hidden"&&root.kids.at(j).index("entity")==0)push(j,-1,true);
        }
        for(auto &o:objs){
            o.layerHidden=o.locked=false;
            if(invisible.isEmpty()&&locked.isEmpty())continue;
            for(auto &p:o.node(std::as_const(doc)).find("editor").kv)if(p.key=="visgroupid"){
                o.layerHidden|=invisible.contains(p.val);o.locked|=locked.contains(p.val);
            }
        }
    }
    void ids(const Node &n){nextId=qMax(nextId,n.get("id").toInt()+1);for(auto &k:n.kids)ids(k);}
    static Scene load(QString path,ResolveModel resolve={}){
        Scene s;s.resolver=std::move(resolve);try{B b=readFile(path);if(b.isEmpty())throw QString("Не удалось прочитать ")+path;
            s.doc=Parser(b).parse();s.ids(s.doc);s.index();
        }catch(const QString &e){s.error=e;}return s;
    }
    B uid(){return B::number(nextId++);}
    void renumber(Node &n){if(!n.get("id").isEmpty())n.set("id",uid());for(auto &k:n.kids)renumber(k);}
    Node makeSide(V a,V b,V c,B mat,float scale=.125f){
        V norm=cross(c-a,b-a).normalized();B suffix=" 0] "+fmt(scale);
        return Node{"side",{{"id",uid()},{"plane",plane(a,b,c)},{"material",mat},
          {"uaxis","["+str(tangent(norm))+suffix},{"vaxis","["+str(texV(norm))+suffix},
          {"rotation","0"},{"lightmapscale","16"},{"smoothing_groups","0"}}};
    }
    Node block(V lo,V hi,B mat,float scale=.125f){
        Node s{"solid",{{"id",uid()}}};
        for(int i=0;i<3;i++){
            int j=(i+1)%3,k=(i+2)%3;
            V u=axis(j)*(hi[j]-lo[j]),v=axis(k)*(hi[k]-lo[k]),p=lo+axis(i)*(hi[i]-lo[i]);
            s.kids.append(makeSide(lo,lo+u,lo+u+v,mat,scale));
            s.kids.append(makeSide(p,p+v,p+v+u,mat,scale));
        }return s;
    }
    Node entity(B cls,V at){
        Node n{"entity",{{"id",uid()},{"classname",cls},{"origin",str(at)},{"angles","0 0 0"}}};
        if(cls=="light_dynamic"){n.set("_light","255 220 176");n.set("brightness","3");n.set("distance","256");n.set("spawnflags","0");}
        if(cls=="light"||cls=="light_spot"){n.set("_light","255 232 207 180");n.set("_zero_percent_distance","420");}
        if(cls=="light_spot"){n.set("pitch","-90");n.set("_cone","45");n.set("_inner_cone","25");}
        return n;
    }
    void insert(Node n){if(n.kind=="solid")doc.child("world").kids.append(n);else doc.kids.append(n);}
    void remove(QSet<int> sel){
        QList<int> roots,brushes;
        for(int i:sel){const auto &o=objs.at(i);if(o.child<0)roots.append(o.root);else brushes.append(o.child);}
        std::sort(brushes.rbegin(),brushes.rend());std::sort(roots.rbegin(),roots.rend());
        auto &w=doc.child("world");for(int i:brushes)w.kids.removeAt(i);for(int i:roots)doc.kids.removeAt(i);
    }
};
static void transform(Node &n,const QMatrix4x4 &m,float angle=0){
    if(n.kind=="side"){
        auto t=numbers(n.get("plane"));V a(t[0],t[1],t[2]),b(t[3],t[4],t[5]),c(t[6],t[7],t[8]);
        n.set("plane",plane(m*a,m*b,m*c));
        for(B key:QList<B>{"uaxis","vaxis"}){
            auto x=numbers(n.get(key));if(!x[4])continue;
            V before(x[0],x[1],x[2]),after=m.inverted().transposed().mapVector(before);
            float shift=x[3]+(dot(before,a)-dot(after,m*a))/x[4];
            n.set(key,"["+str(after.normalized())+" "+fmt(shift)+"] "+fmt(x[4]/qMax(.0001f,after.length())));
        }
    }
    if(n.kind=="dispinfo")n.set("startposition","["+str(m*vec(n.get("startposition")))+"]");
    if(!n.get("origin").isEmpty())n.set("origin",str(m*vec(n.get("origin"))));
    if(n.kind=="entity"&&angle){
        V a=vec(n.get("angles"));QMatrix4x4 r=m;
        r.rotate(a.y(),0,0,1);r.rotate(a.x(),0,1,0);r.rotate(a.z(),1,0,0);
        float h=std::hypot(r(0,0),r(1,0));
        V orientation(std::atan2(-r(2,0),h)/rad,
             (h>.00001f?std::atan2(r(1,0),r(0,0)):std::atan2(-r(0,1),r(1,1)))/rad,
             h>.00001f?std::atan2(r(2,1),r(2,2))/rad:0.f);
        if(orientation.y()<-.0001f)orientation.setY(orientation.y()+360);
        n.set("angles",str(orientation));
    }
    for(auto &s:n.kids)if(s.kind=="side"||s.kind=="solid"||s.kind=="dispinfo"||s.kind=="hidden")transform(s,m,angle);
}

