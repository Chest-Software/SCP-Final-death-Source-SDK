// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// Compiled with Panel.cpp so the same control is available to all VGUI clients.
#include <tier0/memdbgoff.h>
#include <vgui_controls/DocumentPanel.h>
#include <algorithm>
#include <map>
#include <string>
#include <vector>
#include <deque>
#include <cmath>
#include <tier2/tier2.h>
#include <tier3/tier3.h>
#include <VGuiMatSurface/IMatSystemSurface.h>
#include <materialsystem/imaterialsystem.h>
#include <materialsystem/itexture.h>
#ifdef _WIN32
#include "DocumentScript.h"
#include <sourceui/window.h>
bool SourceDocumentDecode(const void*,unsigned,bool,int&,int&,std::vector<unsigned char>&);
#endif
#include <cstdlib>

namespace vgui {
float DocumentPanel::Scale(int w,int h) {
    return clamp(Min(w/1280.f,h/720.f),0.45f,4.f);
}
// Batch horizontal spans of equal coverage. No per-radius textures or GPU state changes.
void DocumentPanel::RoundedBox(int radius,int x,int y,int w,int h,Color c) {
    if(w<=0 || h<=0 || !c.a()) return;
    auto s=surface();
    s->DrawSetTexture(-1);
    s->DrawSetColor(c);
    const int r=clamp(radius,0,Min(128,Min(w,h)/2));
    if(!r) { s->DrawFilledRect(x,y,x+w,y+h); return; }
    IntRect spans[257];
    int n=0;
    if(h>2*r) spans[n++]={x,y+r,x+w,y+h-r};
    int edges[128],coverage[128];
    for(int i=0;i<r;i++) {
        float dy=r-i-.5f;
        float edge=r-sqrtf(float(r*r)-dy*dy);
        int k=int(edge);
        edges[i]=k;
        coverage[i]=int((1.f-edge+k)*4+.5f);
        if(coverage[i]<4) ++k;
        spans[n++]={x+k,y+i,x+w-k,y+i+1};
        spans[n++]={x+k,y+h-i-1,x+w-k,y+h-i};
    }
    s->DrawFilledRectArray(spans,n);
    for(int a=1;a<4;a++) {
        n=0;
        for(int i=0;i<r;i++) if(coverage[i]==a) {
            int l=x+edges[i],right=x+w-1-edges[i];
            for(int yy : {y+i,y+h-i-1}) {
                spans[n++]={l,yy,l+1,yy+1}; spans[n++]={right,yy,right+1,yy+1};
            }
            if(n>=252) { s->DrawSetColor(c.r(),c.g(),c.b(),c.a()*a/4); s->DrawFilledRectArray(spans,n); n=0; }
        }
        if(n) { s->DrawSetColor(c.r(),c.g(),c.b(),c.a()*a/4); s->DrawFilledRectArray(spans,n); }
    }
}

namespace markup {
using Str=std::string;
using Props=std::map<Str,Str>;
using List=std::vector<Str>;
static Str trim(const Str& t) {
    size_t a=t.find_first_not_of(" \t\r\n");
    return a==Str::npos ? "" : t.substr(a,t.find_last_not_of(" \t\r\n")-a+1);
}
static Str get(const Props& p,const Str& k,const Str& fallback="") {
    auto i=p.find(k);
    return i==p.end()?fallback:i->second;
}
static List split(const Str& s,char delimiter=' ') {
    List list;
    size_t start=0;
    for(size_t i=0;i<=s.size();i++) if(i==s.size() || s[i]==delimiter || (delimiter==' ' && isspace((unsigned char)s[i]))) {
        auto item=trim(s.substr(start,i-start));
        if(!item.empty()) list.push_back(item);
        start=i+1;
    }
    return list;
}
static Str decode(Str t) {
    const char *entities[][2]={{"&lt;","<"},{"&gt;",">"},{"&quot;","\""},{"&apos;","'"},{"&amp;","&"}};
    for(auto& pair:entities) {
        size_t i=0;
        while((i=t.find(pair[0],i))!=Str::npos) { t.replace(i,strlen(pair[0]),pair[1]); ++i; }
    }
    return t;
}
static bool load(IFileSystem *fs,const Str& path,const char *ext,Str& data,bool image=false,bool module=false) {
    if(!fs || path.empty() || path.size()>=MAX_PATH || path.find("..")!=Str::npos ||
        path.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-./")!=Str::npos ||
        V_stricmp(V_GetFileExtension(path.c_str()) ? V_GetFileExtension(path.c_str()) : "",ext)) return false;
    auto bits=split(path,'/');
    if(module) {
        if(path.find("panorama/scripts/")!=0 && path!="panorama/styles/sourceui.css") return false;
    } else if(path.compare(0,3,"ui/") && !(path.find("gamemodes/")==0 && bits.size()>=5 &&
        bits[2]=="content" && bits[3]=="ui")) return false;
    auto file=fs->Open(path.c_str(),"rb",module?"MOD":"GAME");
    if(!file) return false;
    unsigned int len=fs->Size(file);
    bool ok=len>0 && len<=(image?8u*1024*1024:256u*1024);
    if(ok) { data.resize(len); ok=fs->Read(&data[0],len,file)==int(len); }
    fs->Close(file);
    return ok && (image || data.find('\0')==Str::npos);
}
static float number(const Str& t,float fallback=0) {
    char *end;
    float v=strtof(t.c_str(),&end);
    return end==t.c_str() || !std::isfinite(v) ? fallback : clamp(v,-10000.f,10000.f);
}
static int rounded(float n) { return int(floorf(n+.5f)); }
static Color color(Str t,Color fallback=Color(0,0,0,0)) {
    if(t=="transparent") return Color(0,0,0,0);
    if(t=="white") return Color(255,255,255,255);
    if(t=="black") return Color(0,0,0,255);
    if(t.size() && t[0]=='#') {
        t.erase(0,1);
        if(t.size()==3 || t.size()==4) { Str v; for(auto c:t) { v+=c; v+=c; } t=v; }
        if((t.size()!=6 && t.size()!=8) || t.find_first_not_of("0123456789abcdefABCDEF")!=Str::npos) return fallback;
        if(t.size()==6) t+="ff";
        auto v=strtoul(t.c_str(),nullptr,16);
        return Color((v>>24)&255,(v>>16)&255,(v>>8)&255,v&255);
    }
    if(!t.compare(0,4,"rgb(") || !t.compare(0,5,"rgba(")) {
        auto a=split(t.substr(t.find('(')+1),',');
        if(a.size()>=3) return Color(clamp(rounded(number(a[0])),0,255),clamp(rounded(number(a[1])),0,255),
            clamp(rounded(number(a[2])),0,255),a.size()>3?clamp(rounded(number(a[3])*255),0,255):255);
    }
    return fallback;
}
static Color mix(Color a,Color b,float k) {
    return Color(rounded(a.r()+(b.r()-a.r())*k),rounded(a.g()+(b.g()-a.g())*k),
        rounded(a.b()+(b.b()-a.b())*k),rounded(a.a()+(b.a()-a.a())*k));
}
static Color fade(Color c,float a) { return Color(c.r(),c.g(),c.b(),rounded(c.a()*a)); }
static void declarations(Props& out,const Str& text) {
    for(auto& item:split(text,';')) {
        auto i=item.find(':');
        if(i==Str::npos) continue;
        Str key=trim(item.substr(0,i)), value=trim(item.substr(i+1));
        if(key=="background") key="background-color";
        out[key]=value;
        if(key=="border") {
            auto a=split(value);
            if(!a.empty()) { out["border-width"]=a.front(); out["border-color"]=a.back(); }
        }
    }
}
struct Rule { Str media; List parts; Props style; int priority=0; };
struct Look {
    Color bg=Color(0,0,0,0),fg=Color(255,255,255,255),edge=Color(0,0,0,0);
    float radius=0,opacity=1,shift=0,dx=0;
};
#include "DocumentStyle.inl"
struct Node {
    Motion motion;
    Props vars;
    Str image,assetBase;
    std::vector<Line> rows;
    int lineHeight=0,scroll=0,limit=0;
    bool clip=false,arial=false;
    int parent=-1;
    std::vector<int> children;
    Str tag,id,text,originalId;
    bool button() const {
        return tag=="button" || tag=="Button" || tag=="TextButton" ||
            tag=="RadioButton" || tag=="ToggleButton" || attr.count("onactivate");
    }
    Props attr,local,css;
    int x=0,y=0,w=0,h=0,font=18,weight=500,pad[4]={},border=0;
    bool visible=false,initialized=false;
    double start=0;
    float duration=0;
    Str easing;
    Look from,to;
    Look sample(double now) const {
        if(duration<=0 || now>=start+duration) return to;
        float k=clamp(float((now-start)/duration),0.f,1.f);
        if(easing=="ease-out") k=1-(1-k)*(1-k)*(1-k);
        else if(easing=="ease-in") k=k*k;
        else if(easing!="linear") k=k*k*(3-2*k);
        return blendLook(from,to,k);
    }
    bool hasClass(const Str& name) const {
        auto all=split(get(attr,"class"));
        return std::find(all.begin(),all.end(),name)!=all.end();
    }
};
struct Event { Str type,id,value; };
static HFont fontFor(int size,int weight,bool arial) {
    static std::map<int,HFont> cache;
    int key=size*1000+weight+(arial?1000000:0);
    auto& f=cache[key];
    if(!f) {
        f=surface()->CreateFont();
        surface()->SetFontGlyphSet(f,arial?"Arial":"Segoe UI",size,weight,0,0,ISurface::FONTFLAG_ANTIALIAS);
    }
    return f;
}
}
using namespace markup;
struct DocumentPanel::View {
    std::vector<Node> nodes;
    std::map<Str,int> ids;
    std::vector<int> unused;
    std::vector<Rule> rules;
    std::deque<Event> events;
    Event current;
    Str result;
    int root=-1,hover=-1,focus=-1,pressed=-1,width=0,height=0;
    float scale=1;
    bool dirty=true;

    #include "DocumentSheets.inl"
    #include "DocumentPanorama.inl"
#ifdef _WIN32
    SourceMenuScript script;
#endif
    bool parse(IFileSystem *fs,const Str& path) {
        fileSystem=fs;
        directory=path.substr(0,path.rfind('/')+1);
        panorama=path.size()>4 && path.substr(path.size()-4)==".xml";
        if(!parseFile(path,-1,0) || root<0) return false;
        std::stable_sort(rules.begin(),rules.end(),[](const Rule& a,const Rule& b){return a.priority<b.priority;});
        // Only the body and its descendants are addressable from a script.
        for(int i=0;i<int(nodes.size());i++) {
            int k=i;
            while(k>=0 && k!=root) k=nodes[k].parent;
            if(k<0 && !nodes[i].id.empty()) ids.erase(nodes[i].id);
            if(i>root && k<0) return false;
        }
        return !panorama || !nodes[root].children.empty();
    }
    bool parseFile(const Str& path,int parent,int depth) {
        Str html;
#ifdef _WIN32
        bool pause=path=="panorama/layout/pages/main-menu/pause-menu.xml";
        if(depth==0 && (pause || path=="panorama/layout/pages/main-menu/main-menu.xml")) {
            Str css,program;
            auto menu=SourceUI::Menu();
            if(!readMenuModules(program,css) || !script.Start(html,program,pause,menu?Max(0,menu->Modes()):0) || !stylesheet(css)) {
                Warning("[SourceUI] Could not initialize the compiled P2CE menu\n");
                return false;
            }
            directory="ui/panorama/";
        } else
#endif
        if(depth>8 || !load(fileSystem,path,panorama?"xml":"html",html)) return false;
        if((markupBytes+=html.size())>512*1024) return false;
        return parseMarkup(path,parent,depth,html);
    }
    bool parseMarkup(const Str& path,int parent,int depth,const Str& html) {
        std::vector<int> stack;
        bool seenRoot=false,styles=false;
        for(size_t i=0;i<html.size();) {
            auto a=html.find('<',i);
            if(a==Str::npos) { if(!trim(html.substr(i)).empty()) return false; break; }
            if(!stack.empty() && !styles) {
                auto text=trim(html.substr(i,a-i));
                if(!text.empty()) nodes[stack.back()].text+=decode(text);
            }
            if(html.compare(a,4,"<!--")==0) {
                auto e=html.find("-->",a+4); if(e==Str::npos) return false;
                i=e+3; continue;
            }
            if(panorama && !html.compare(a,2,"<?")) {
                auto end=html.find("?>",a+2); if(end==Str::npos) return false;
                i=end+2; continue;
            }
            auto b=html.find('>',a+1);
            if(panorama) {
                // Comparisons in a quoted handler are part of the attribute.
                for(size_t q=a+1;q<b;) {
                    q=html.find_first_of("\"'>",q);
                    if(q==Str::npos || html[q]=='>') break;
                    q=html.find(html[q],q+1);
                    if(q==Str::npos) return false;
                    if(q>b) b=html.find('>',q+1);
                    ++q;
                }
            }
            if(b==Str::npos) return false;
            auto token=trim(html.substr(a+1,b-a-1));
            i=b+1;
            if(token.empty()) return false;
            if(token[0]=='!') continue;
            if(token[0]=='/') {
                if(styles) {
                    if(trim(token.substr(1))!="styles") return false;
                    styles=false; continue;
                }
                if(stack.empty() || nodes[stack.back()].tag!=trim(token.substr(1))) return false;
                stack.pop_back(); continue;
            }
            bool single=token.back()=='/';
            if(single) token.pop_back();
            size_t j=token.find_first_of(" \t\n\r");
            Node n;
            n.tag=token.substr(0,j);
            if(n.tag.empty() || n.tag=="script" || n.tag=="iframe") return false;
            while(j<token.size()) {
                j=token.find_first_not_of(" \t\r\n",j);
                if(j==Str::npos) break;
                auto keyEnd=token.find_first_of("= \t\r\n",j);
                Str key=token.substr(j,keyEnd-j);
                if(key.empty()) return false;
                j=token.find_first_not_of(" \t\r\n",keyEnd);
                if(j==Str::npos || token[j]!='=') { n.attr[key]=key; continue; }
                j=token.find_first_not_of(" \t\r\n",j+1);
                if(j==Str::npos || (token[j]!='"' && token[j]!='\'')) return false;
                auto end=token.find(token[j],j+1);
                if(end==Str::npos) return false;
                n.attr[key]=decode(token.substr(j+1,end-j-1)); j=end+1;
            }
            if(panorama) {
                if(stack.empty()) {
                    if(seenRoot || n.tag!="root" || single) return false;
                    seenRoot=true;
                } else if(styles) {
                    if(n.tag!="include" || !single || !includeSheet(path,get(n.attr,"src"))) return false;
                    continue;
                } else if(stack.size()==1 && n.tag=="styles") {
                    styles=!single; continue;
                } else if(stack.size()==1 && (n.tag=="scripts" || n.tag=="snippets")) {
                    if(!single) {
                        Str close="</"+n.tag+">";
                        auto end=html.find(close,i); if(end==Str::npos) return false;
                        i=end+close.size();
                    }
                    continue;
                }
                if(n.tag=="root" && !stack.empty()) return false;
                n.text=get(n.attr,"text");
                if(get(n.attr,"enabled")=="false") n.attr["disabled"]="disabled";
                // Frames and repeated decorative panels can share an XML id.
                // Keep the first lookup stable; events need an unambiguous target.
                Str id=get(n.attr,"id");
                if(!id.empty() && ids.count(id)) n.originalId=id;
                if(!n.originalId.empty() || (id.empty() && (n.button() || n.attr.count("onmouseover") || n.attr.count("onmouseout"))))
                    n.attr["id"]="__panorama_"+std::to_string(nodes.size());
            } else if(n.tag=="link") {
                if(get(n.attr,"rel")!="stylesheet") continue;
                Str css;
                if(!load(fileSystem,directory+get(n.attr,"href"),"css",css)) return false;
                if((bytes+=css.size())>512*1024 || !stylesheet(css)) return false;
                continue;
            }
            if(!panorama && n.tag=="style") {
                auto e=html.find("</style>",i);
                if(e==Str::npos || !stylesheet(html.substr(i,e-i))) return false;
                i=e+8; continue;
            }
            if(!panorama && n.tag=="meta") continue;
            if(stack.size()>=48 || nodes.size()>=1024) return false;
            int index=int(nodes.size());
            n.parent=stack.empty()?parent:stack.back();
            if(panorama) {
                int level=0;
                for(int k=n.parent;k>=0;k=nodes[k].parent) if(++level>=48) return false;
            }
            n.id=get(n.attr,"id");
            if(n.tag=="input") n.attr.emplace("value","");
            if(!n.id.empty() && !ids.emplace(n.id,index).second) return false;
            if(panorama ? n.parent<0 : n.tag=="body") { if(root>=0) return false; root=index; }
            declarations(n.local,get(n.attr,"style"));
            if(n.parent>=0) nodes[n.parent].children.push_back(index);
            if(!single && (panorama || (n.tag!="input" && n.tag!="img" && n.tag!="br" && n.tag!="hr"))) stack.push_back(index);
            nodes.push_back(std::move(n));
            if(panorama) nodes[index].assetBase=depth?path:directory;
            if(panorama && nodes[index].tag=="Frame" && nodes[index].attr.count("src")) {
                auto src=resource(path,get(nodes[index].attr,"src"));
                if(!parseFile(src,index,depth+1)) return false;
            }
        }
        return stack.empty() && (!panorama || seenRoot);
    }
    // Replace only the DOM. Retain the live script context, styles and texture cache.
    bool replacePage(const Str& html) {
        View page;
        page.panorama=true;
        page.directory=directory;
        if(!page.parseMarkup(directory,-1,0,html) || page.root<0 || page.nodes[page.root].children.empty()) return false;
        nodes.swap(page.nodes);
        ids.swap(page.ids);
        root=page.root;
        unused.clear();
        events.clear();
        focus=hover=pressed=-1;
        dirty=true;
        return true;
    }

    bool append(int parent,const Str& tag,const Str& id) {
        if(id.empty() || ids.count(id) || tag.empty() || tag=="script" ||
            id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=Str::npos) return false;
        int depth=0;
        for(int k=parent;k>=0;k=nodes[k].parent) if(++depth>=48) return false;
        int i;
        if(!unused.empty()) { i=unused.back(); unused.pop_back(); }
        else {
            if(nodes.size()>=1024) return false;
            i=int(nodes.size()); nodes.emplace_back();
        }
        auto& child=nodes[i];
        child.parent=parent; child.tag=tag; child.id=id; child.attr["id"]=id;
        if(tag=="input") child.attr["value"]="";
        nodes[parent].children.push_back(i);
        ids[id]=i; dirty=true;
        return true;
    }
    void erase(int i) {
        auto& n=nodes[i];
        for(int j:n.children) erase(j);
        if(i==focus) focus=-1;
        if(i==hover) hover=-1;
        if(i==pressed) pressed=-1;
        if(!n.id.empty()) {
            ids.erase(n.id);
            events.erase(std::remove_if(events.begin(),events.end(),[&](const Event& e){return e.id==n.id;}),events.end());
        }
        n=Node{}; unused.push_back(i); dirty=true;
    }
    bool match(int i,const Str& s) const {
        if(i<0 || nodes[i].tag.empty()) return false;
        if(s==":root") return i==root;
        const auto& n=nodes[i];
        for(size_t j=0;j<s.size();) {
            char c=s[j];
            auto k=s.find_first_of(".#:",j+1);
            Str part=s.substr(j,k-j);
            if(c=='#') { if(n.id!=part.substr(1) && (n.originalId.empty() || n.originalId!=part.substr(1))) return false; }
            else if(c=='.') { if(!n.hasClass(part.substr(1))) return false; }
            else if(c==':') {
                if(!(part==":hover" && i==hover) && !(part==":focus" && i==focus) &&
                   !(part==":active" && i==pressed) && !(part==":disabled" && n.attr.count("disabled")) &&
                   !(panorama && (part==":selected" || part==":checked") && get(n.attr,"selected")=="true")) return false;
            } else if(part!="*" && part!=n.tag) return false;
            j=k;
        }
        return true;
    }
    bool matches(int i,const List& parts) const {
        if(parts.empty() || !match(i,parts.back())) return false;
        for(int k=int(parts.size())-2;k>=0;k--) {
            i=nodes[i].parent;
            if(panorama && parts[k]==">") {
                if(--k<0 || !match(i,parts[k])) return false;
                continue;
            }
            while(i>=0 && !match(i,parts[k])) i=nodes[i].parent;
            if(i<0) return false;
        }
        return true;
    }
    int find(const Str& s) const {
        if(s.empty()) return -1;
        if(s[0]=='#' && s.find_first_of(" .:")==Str::npos) {
            auto p=ids.find(s.substr(1)); return p==ids.end()?-1:p->second;
        }
        auto parts=split(s);
        for(int i=root;i<int(nodes.size());++i) if(matches(i,parts)) return i;
        return -1;
    }
    #include "DocumentLayout.inl"
    void style(int i,double now) {
        Node& n=nodes[i];
        auto& css=n.css;
        css.clear();
        for(auto& rule:rules) if(mediaMatch(rule.media) && matches(i,rule.parts))
            for(auto& p:rule.style) css[p.first]=p.second;
        for(auto& p:n.local) css[p.first]=p.second;
        if(panorama) panoramaStyle(n);
        n.vars.clear();
        if(i!=root)n.vars=nodes[n.parent].vars;
        for(auto& item:css)if(item.first.find("--")==0)n.vars[item.first]=item.second;
        for(auto& item:css)if(item.second.find("var(")!=Str::npos)item.second=resolveVars(item.second,n.vars);
        Str overflow=get(css,"overflow-y",get(css,"overflow"));
        n.clip=overflow=="hidden" || overflow=="auto" || overflow=="scroll";
        auto background=get(css,"background-image",get(css,"background-color"));
        n.image=(n.tag=="img" || (panorama && n.tag=="Image"))?get(n.attr,"src"):"";
        if(background.find("gradient(")!=Str::npos)n.image=background;
        if(background.size()>5 && background.find("url(")==0){
            n.image=trim(background.substr(4,background.size()-5));
            if(n.image.size()>1 && (n.image.front()=='"' || n.image.front()=='\'')) n.image=n.image.substr(1,n.image.size()-2);
        }
        if(panorama && !n.image.empty() && n.image.find("gradient(")==Str::npos)
            n.image=resource(n.assetBase,n.image);
        n.visible=get(css,"display")!="none";
        Node *parent=i==root ? nullptr : &nodes[n.parent];
        n.font=clamp(length(get(css,"font-size"),parent?parent->font:18,parent?parent->font:rounded(18*scale)),8,128);
        n.arial=get(css,"font-family",parent && parent->arial?"Arial":"Segoe UI")=="Arial";
        auto weight=get(css,"font-weight");
        n.weight=weight=="bold"?700:weight=="normal"?400:clamp(int(number(weight,parent?float(parent->weight):500)),100,900);
        n.border=clamp(length(get(css,"border-width"),width),0,128);
        auto p=tokens(get(css,"padding"));
        const char *keys[]={"padding-top","padding-right","padding-bottom","padding-left"};
        for(int k=0;k<4;k++) {
            int idx=k<int(p.size())?k:k==3 && p.size()>1?1:0;
            n.pad[k]=n.border+Max(0,length(get(css,keys[k],p.empty()?"":p[idx]),width));
        }
        Look next;
        if(parent)next.fg=parent->to.fg;
        next=visuals(next,css);
        animate(n,next,now);
        if(!n.initialized || next.bg!=n.to.bg || next.edge!=n.to.edge || next.fg!=n.to.fg ||
            next.radius!=n.to.radius || next.opacity!=n.to.opacity || next.shift!=n.to.shift || next.dx!=n.to.dx) {
            n.from=n.initialized?n.sample(now):next;
            n.to=next; n.duration=0; n.start=now; n.easing="ease";
            for(auto& part:split(get(css,"transition"))) {
                if(part.back()=='s' && isdigit((unsigned char)part.front())) n.duration=clamp(number(part)*(part.find("ms")==Str::npos?1.f:.001f),0.f,60.f);
                if(part=="linear" || part.find("ease")==0) n.easing=part;
            }
            if(!n.initialized) {
                auto intro=split(get(css,"animation"));
                if(!intro.empty() && intro[0]=="fade-in") {
                    n.from.opacity=0;
                    if(intro.size()>1) n.duration=clamp(number(intro[1])*(intro[1].find("ms")==Str::npos?1.f:.001f),0.f,60.f);
                }
            }
            n.initialized=true;
        }
    }
    void layout(int i,int x,int y,int w,int h,double now) {
        auto& n=nodes[i];
        n.x=x; n.y=y; n.w=w; n.h=h;
        n.lineHeight=Max(1,length(get(n.css,"line-height"),n.font,rounded(n.font*1.18f)));
        n.rows=lines(n,w-n.pad[1]-n.pad[3]);
        x+=n.pad[3]; y+=n.pad[0];
        w=Max(0,w-n.pad[1]-n.pad[3]); h=Max(0,h-n.pad[0]-n.pad[2]);
        bool row=panorama ? get(n.css,"flow-children")=="right" :
            get(n.css,"display")=="flex" && get(n.css,"flex-direction")!="column";
        int gap=length(get(n.css,"gap"),row?w:h),count=0,used=0;
        bool grid=get(n.css,"display")=="grid";
        int gapX=length(get(n.css,"column-gap",get(n.css,"gap")),w);
        int gapY=length(get(n.css,"row-gap",get(n.css,"gap")),h);
        float grow=0;
        for(auto j:n.children) {
            style(j,now);
            auto& c=nodes[j];
            if(!c.visible) continue;
            auto& css=c.css;
            bool abs=get(css,"position")=="absolute";
            c.w=Max(0,length(get(css,"width"),w,(abs || !row)?w:0));
            c.h=Max(0,length(get(css,"height"),h,row && !abs?h:c.font*3/2+c.pad[0]+c.pad[2]));
            c.w=Max(length(get(css,"min-width"),w),Min(c.w,length(get(css,"max-width"),w,32768)));
            if(!row && !css.count("height") && !c.text.empty()){
                int linesCount=int(lines(c,c.w-c.pad[1]-c.pad[3]).size());
                if(linesCount>1)c.h=linesCount*Max(1,length(get(css,"line-height"),c.font,rounded(c.font*1.18f)))+c.pad[0]+c.pad[2];
            }
            c.h=Max(length(get(css,"min-height"),h),Min(c.h,length(get(css,"max-height"),h,32768)));
            if(abs) {
                int l=length(get(css,"left"),w),t=length(get(css,"top"),h);
                int r=length(get(css,"right"),w),b=length(get(css,"bottom"),h);
                if(css.count("left") && css.count("right") && !css.count("width")) c.w=Max(0,w-l-r);
                if(css.count("top") && css.count("bottom") && !css.count("height")) c.h=Max(0,h-t-b);
                if(!css.count("left") && css.count("right")) l=w-r-c.w;
                if(!css.count("top") && css.count("bottom")) t=h-b-c.h;
                if(panorama) {
                    auto ha=get(css,"horizontal-align"),va=get(css,"vertical-align");
                    l+=ha=="center"?(w-c.w)/2:ha=="right"?w-c.w:0;
                    t+=va=="center"?(h-c.h)/2:va=="bottom"?h-c.h:0;
                }
                layout(j,x+l,y+t,c.w,c.h,now);
            } else {
                float flex=Max(0.f,number(get(css,"flex-grow",get(css,"flex"))));
                if(flex>0 && !css.count(row?"width":"height")) (row?c.w:c.h)=0;
                if(row && !c.w && !flex && !css.count("width")) {
                    wchar_t text[512]={}; V_UTF8ToUnicode(c.text.c_str(),text,sizeof(text));
                    int tw,th; surface()->GetTextSize(fontFor(c.font,c.weight,c.arial),text,tw,th);
                    c.w=tw+c.pad[1]+c.pad[3];
                }
                used+=row?c.w:c.h; grow+=flex; ++count;
            }
        }
        if(grid){
            auto cols=tracks(get(n.css,"grid-template-columns"),w,gapX,1);
            int columns=int(cols.size()), needed=(count+columns-1)/columns;
            auto rows=tracks(get(n.css,"grid-template-rows"),h,gapY,needed);
            int k=0;
            for(int j:n.children){
                auto& c=nodes[j];
                if(!c.visible || get(c.css,"position")=="absolute")continue;
                int col=clamp((int)number(get(c.css,"grid-column"),float(k%columns+1))-1,0,columns-1);
                int line=clamp((int)number(get(c.css,"grid-row"),float(k/columns+1))-1,0,1023);
                int left=x,top=y;
                for(int q=0;q<col;q++)left+=cols[q]+gapX;
                for(int q=0;q<line;q++)top+=rows[q%rows.size()]+gapY;
                int cw=cols[col],ch=rows[line%rows.size()];
                layout(j,left,top,Max(0,length(get(c.css,"width"),cw,cw)),Max(0,length(get(c.css,"height"),ch,ch)),now);
                ++k;
            }
        } else {
        int spare=Max(0,(row?w:h)-used-gap*Max(0,count-1)),pos=0;
        auto justify=get(n.css,"justify-content");
        if(grow==0) {
            if(justify=="center") pos=spare/2;
            if(justify=="flex-end") pos=spare;
            if(justify=="space-between" && count>1) gap+=spare/(count-1);
        }
        for(auto j:n.children) {
            auto& c=nodes[j];
            if(!c.visible || get(c.css,"position")=="absolute") continue;
            if(grow>0) {
                float flex=Max(0.f,number(get(c.css,"flex-grow",get(c.css,"flex"))));
                (row?c.w:c.h)+=rounded(spare*flex/grow);
            }
            auto align=get(c.css,"align-self",get(n.css,"align-items"));
            int room=row?h-c.h:w-c.w;
            int offset=align=="center"?room/2:align=="flex-end"?room:0;
            layout(j,x+(row?pos:offset),y+(row?offset:pos),c.w,c.h,now);
            pos+=gap+(row?c.w:c.h);
        }
        }
        int bottom=y+int(n.rows.size())*n.lineHeight;
        for(auto j:n.children) if(nodes[j].visible)bottom=Max(bottom,nodes[j].y+nodes[j].h);
        Str overflow=get(n.css,"overflow-y",get(n.css,"overflow"));
        n.limit=(overflow=="auto" || overflow=="scroll")?Max(0,bottom-y-h):0;
        n.scroll=clamp(n.scroll,0,n.limit);
    }
    void update(int w,int h) {
        if(!dirty && w==width && h==height) return;
        dirty=false; width=w; height=h; scale=DocumentPanel::Scale(w,h);
        auto now=Plat_FloatTime();
        style(root,now); layout(root,0,0,w,h,now);
    }
    #include "DocumentPaint.inl"
    void send(int i,const char *type) {
        if(panorama && i>=0 && !strcmp(type,"click")) {
            auto& n=nodes[i];
            if(n.tag=="RadioButton" || n.tag=="ToggleButton") {
                if(n.tag=="RadioButton" && n.attr.count("group"))
                    for(auto& other:nodes) if(other.tag=="RadioButton" && get(other.attr,"group")==n.attr["group"])
                        other.attr["selected"]="false";
                n.attr["selected"]=n.tag=="RadioButton" || get(n.attr,"selected")!="true"?"true":"false";
                dirty=true;
            }
        }
        if(i<0 || events.size()>=128) return;
        events.push_back({type,nodes[i].id,get(nodes[i].attr,"value")});
    }
    bool interactive(int i) const {
        for(;i>=0;i=nodes[i].parent) {
            if(!nodes[i].visible || nodes[i].attr.count("disabled")) return false;
            if(i==root) return true;
        }
        return false;
    }
    void setFocus(int i) {
        if(i!=focus) { send(focus,"blur"); focus=i; send(i,"focus"); dirty=true; }
    }
    void move(int i) {
        if(i!=hover) { send(hover,"mouseleave"); hover=i; send(i,"mouseenter"); dirty=true; }
    }
};

DocumentPanel::Layer::~Layer(){ delete view; }
bool DocumentPanel::Layer::Load(const char *path,const char *variant){
    if(attempted || !g_pFullFileSystem)return view!=nullptr;
    attempted=true;
    auto candidate=new View;
    if(!candidate->parse(g_pFullFileSystem,path)){ delete candidate; return false; }
    view=candidate;
    if(variant)view->nodes[view->root].attr["class"]+=Str(" ")+variant;
    return true;
}
void DocumentPanel::Layer::Set(const char *key,const char *value){
    if(!view)return;
    auto& prop=view->nodes[view->root].local[key];
    if(prop!=value){ prop=value;view->dirty=true; }
}
void DocumentPanel::Layer::Pixels(const char *key,int value){
    char buf[32];V_snprintf(buf,sizeof(buf),"%dpx",value);Set(key,buf);
}
void DocumentPanel::Layer::Number(const char *key,float value){
    char buf[32];V_snprintf(buf,sizeof(buf),"%.4f",value);Set(key,buf);
}
void DocumentPanel::Layer::Tint(const char *key,Color c){
    char buf[16];V_snprintf(buf,sizeof(buf),"#%02x%02x%02x%02x",c.r(),c.g(),c.b(),c.a());Set(key,buf);
}
void DocumentPanel::Layer::Draw(Panel *host,int x,int y,int w,int h){
    if(!view || !host)return;
    if(w<0)w=host->GetWide();
    if(h<0)h=host->GetTall();
    if(w<=0 || h<=0)return;
    view->update(w,h);
    view->screenX=view->screenY=0;host->LocalToScreen(view->screenX,view->screenY);
    view->paint(view->root,Plat_FloatTime(),1,x,y);
}

DocumentPanel::DocumentPanel(Panel *parent,const char *name):BaseClass(parent,name) {}
DocumentPanel::~DocumentPanel() { delete view; }
bool DocumentPanel::LoadDocument(IFileSystem *fs,const char *path) {
    auto v=new View;
    if(!v->parse(fs,path)) { delete v; return false; }
    delete view; view=v;
    SetPaintBackgroundEnabled(false); SetPaintBorderEnabled(false);
    return true;
}
void DocumentPanel::Paint() {
    if(!view) return;
    view->update(GetWide(),GetTall());
    view->screenX=view->screenY=0;
    LocalToScreen(view->screenX,view->screenY);
    view->paint(view->root,Plat_FloatTime(),1,0,0);
}
bool DocumentPanel::SetElement(const char *selector,const char *operation,const char *key,const char *value) {
    if(!view) return false;
    int i=view->find(selector);
    if(i<0) return false;
    Str op=operation;
    if(op=="scroll"){
        view->update(GetWide(),GetTall());
        auto& elem=view->nodes[i];elem.scroll=clamp(int(number(value)),0,elem.limit);
        view->send(i,"scroll");return true;
    }
    if(op=="append") return view->append(i,key,value);
    auto& n=view->nodes[i];
    if(op=="remove") {
        if(i==view->root || n.parent<0) return false;
        auto& siblings=view->nodes[n.parent].children;
        siblings.erase(std::remove(siblings.begin(),siblings.end(),i),siblings.end());
        view->erase(i);
        return true;
    }
    if(op=="text") { if(n.text==value) return true; n.text=value; }
    else if(op=="attr") {
        if(!strcmp(key,"id")) return false;
        if(view->panorama && !strcmp(key,"enabled")) {
            n.attr[key]=value;
            if(!strcmp(value,"false")) n.attr["disabled"]="disabled";
            else n.attr.erase("disabled");
        } else if(!strcmp(key,"disabled") && !*value) n.attr.erase(key);
        else {
            if(n.attr.count(key) && n.attr[key]==value) return true;
            n.attr[key]=value;
        }
    } else if(op=="style") {
        Str name=!strcmp(key,"background")?"background-color":key;
        if(!*value) n.local.erase(name);
        else { if(get(n.local,name)==value) return true; n.local[name]=value; }
    } else if(op=="class") {
        bool on=*value=='1';
        if(n.hasClass(key)==on) return true;
        Str classes;
        for(auto& item:split(get(n.attr,"class"))) if(item!=key) classes+=item+" ";
        if(on) classes+=key;
        n.attr["class"]=trim(classes);
    } else if(op=="focus" || op=="click") {
        view->update(GetWide(),GetTall());
        if(!view->interactive(i)) return false;
        if(op=="click") { view->send(i,"click"); return true; }
        RequestFocus();
        view->setFocus(i);
    }
    else return false;
    view->dirty=true;
    return true;
}
const char *DocumentPanel::GetElement(const char *selector,const char *operation,const char *key) {
    if(!view) return nullptr;
    int i=view->find(selector);
    if(i<0) return nullptr;
    auto& n=view->nodes[i];
    Str op=operation;
    if(op=="text") return n.text.c_str();
    if(op=="metrics"){
        view->update(GetWide(),GetTall());
        view->result=std::to_string(!strcmp(key,"width")?n.w:!strcmp(key,"height")?n.h:!strcmp(key,"left")?n.x:!strcmp(key,"top")?n.y:!strcmp(key,"scrollTop")?n.scroll:!strcmp(key,"scrollMax")?n.limit:int(n.rows.size()));
        return view->result.c_str();
    }
    if(op=="attr") view->result=get(n.attr,key);
    else if(op=="style") { view->update(GetWide(),GetTall()); view->result=get(n.css,key); }
    else return n.id.c_str();
    return view->result.c_str();
}
bool DocumentPanel::PollEvent(const char *&type,const char *&id,const char *&value) {
    if(!view || view->events.empty()) return false;
    view->current=std::move(view->events.front()); view->events.pop_front();
#ifdef _WIN32
    // Dispatch at the queue boundary: changing pages during input would invalidate
    // nodes still referenced by the mouse/keyboard handler.
    auto& event=view->current;
    if(view->panorama && event.type=="click") {
        auto target=view->ids.find(event.id);
        if(target!=view->ids.end()) {
            auto key=get(view->nodes[target->second].attr,"sourceui-callback");
            if(!key.empty()) {
                Str next=view->script.Activate(unsigned(number(key)));
                if(next.compare(0,6,"<root>")) event.value=std::move(next);
                else if(view->replacePage(next)) event={"panoramalayout","",""};
                else Warning("[SourceUI] Rejected malformed Panorama page\n");
            }
        }
    }
#endif
    type=view->current.type.c_str(); id=view->current.id.c_str(); value=view->current.value.c_str();
    return true;
}
void DocumentPanel::OnCursorMoved(int x,int y) {
    if(!view) { BaseClass::OnCursorMoved(x,y); return; }
    view->update(GetWide(),GetTall());
    view->move(view->hit(view->root,x,y,Plat_FloatTime()));
}
void DocumentPanel::OnMouseWheeled(int delta) {
    if(view) {
        int x,y;input()->GetCursorPos(x,y);ScreenToLocal(x,y);
        int i=view->hit(view->root,x,y,Plat_FloatTime(),true);
        if(i>=0){
            auto& n=view->nodes[i];
            n.scroll=clamp(n.scroll-rounded(delta*44*view->scale),0,n.limit);
            view->send(i,"scroll");
            OnCursorMoved(x,y);return;
        }
    }
    BaseClass::OnMouseWheeled(delta);
}
void DocumentPanel::OnMousePressed(MouseCode code) {
    if(!view) { BaseClass::OnMousePressed(code); return; }
    if(code==MOUSE_LEFT) {
        int x,y; input()->GetCursorPos(x,y); ScreenToLocal(x,y); DocumentPanel::OnCursorMoved(x,y);
        RequestFocus();
        view->setFocus(view->hover);
        view->pressed=view->hover; view->dirty=true; view->send(view->pressed,"mousedown");
    }
}
void DocumentPanel::OnMouseReleased(MouseCode code) {
    if(!view) { BaseClass::OnMouseReleased(code); return; }
    if(code==MOUSE_LEFT) {
        int x,y; input()->GetCursorPos(x,y); ScreenToLocal(x,y); DocumentPanel::OnCursorMoved(x,y);
        view->send(view->hover,"mouseup");
        if(view->pressed==view->hover) view->send(view->hover,"click");
        view->pressed=-1; view->dirty=true;
    }
}
void DocumentPanel::OnCursorExited() {
    if(view) { view->move(-1); view->pressed=-1; view->dirty=true; }
    else BaseClass::OnCursorExited();
}
void DocumentPanel::OnKeyTyped(wchar_t ch) {
    if(view && view->focus>=0) {
        view->update(GetWide(),GetTall());
        if(!view->interactive(view->focus)) view->setFocus(-1);
    }
    if(!view || view->focus<0) { BaseClass::OnKeyTyped(ch); return; }
    auto& n=view->nodes[view->focus];
    if(n.tag=="input" && !n.attr.count("disabled") && ch>=32 && ch!=127 && n.attr["value"].size()<1024) {
        wchar_t text[]={ch,0}; char buf[8]={}; V_UnicodeToUTF8(text,buf,sizeof(buf));
        n.attr["value"]+=buf; view->dirty=true; view->send(view->focus,"input");
    }
}
void DocumentPanel::OnKeyCodePressed(KeyCode key) {
    if(view && view->focus>=0) {
        view->update(GetWide(),GetTall());
        if(!view->interactive(view->focus)) view->setFocus(-1);
    }
    if(view && key==KEY_TAB) {
        view->update(GetWide(),GetTall());
        int count=int(view->nodes.size());
        for(int offset=1;offset<=count;offset++) {
            int i=(view->focus+offset)%count;
            auto& node=view->nodes[i];
            if(node.id.empty() || (!node.button() && node.tag!="input")) continue;
            if(view->interactive(i)) { view->setFocus(i); break; }
        }
        return;
    }
    if(view && view->focus>=0) {
        auto& n=view->nodes[view->focus];
        if(n.attr.count("disabled")) return;
        if(key==KEY_BACKSPACE && n.tag=="input") {
            auto& val=n.attr["value"];
            if(!val.empty()) {
                size_t p=val.size()-1; while(p>0 && (val[p]&192)==128) --p;
                val.erase(p); view->dirty=true; view->send(view->focus,"input");
            }
            return;
        }
        if(key==KEY_ENTER || key==KEY_XBUTTON_A || (key==KEY_SPACE && n.button())) {
            view->send(view->focus,n.tag=="input"?"submit":"click"); return;
        }
    }
    BaseClass::OnKeyCodePressed(key);
}
}

namespace SourceUI {
namespace {
struct Attached { Skin layer; bool replace=false; };
using Bindings=std::map<vgui::Panel*,Attached>;
Bindings *bindings=nullptr;
}
void Detach(vgui::Panel *host){
    if(!bindings)return;
    bindings->erase(host);
    if(bindings->empty()){delete bindings;bindings=nullptr;}
}
bool Attach(vgui::Panel *host,const char *path,const char *variant,bool replace){
    if(!host || !path)return false;
    Detach(host);
    if(!bindings)bindings=new Bindings;
    auto& entry=(*bindings)[host];
    if(!entry.layer.Load(path,variant)){Detach(host);return false;}
    entry.replace=replace;
    return true;
}
bool DrawAttached(vgui::Panel *host){
    if(!bindings)return false;
    auto found=bindings->find(host);
    if(found==bindings->end())return false;
    found->second.layer.Draw(host);
    return found->second.replace;
}
}
// ---> Chest-Software
