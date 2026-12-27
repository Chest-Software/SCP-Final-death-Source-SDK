// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// Small recursive descent parser. Percentage dimensions resolve against the
// current container; pure numbers in products act as unitless multipliers.
struct Expression {
    const char *p;
    float ref,scale,w,h;
    bool good=true;
    int depth=0;
    void ws(){while(*p && isspace((unsigned char)*p)) ++p;}
    bool take(char ch){ws(); if(*p!=ch) return false; ++p; return true;}
    float primary(){
        ws();
        if(++depth>32){good=false; return 0;}
        float v=0;
        if(take('-')) v=-primary();
        else if(take('+')) v=primary();
        else if(*p=='(' || isalpha((unsigned char)*p)){
            const char *a=p;
            while(isalpha((unsigned char)*p)) ++p;
            Str fn(a,p);
            if(!take('(')) {good=false;return 0;}
            v=sum();
            if(fn=="clamp") {
                if(!take(',')) good=false;
                float mid=sum();
                if(!take(',')) good=false;
                float hi=sum(); v=Max(v,Min(mid,hi));
            } else if(fn=="min" || fn=="max"){
                while(good && take(',')){float b=sum();v=fn=="min"?Min(v,b):Max(v,b);}
            } else if(fn!="" && fn!="calc") good=false;
            if(!take(')')) good=false;
        } else {
            char *end=nullptr;
            v=strtof(p,&end);
            if(end==p) {good=false;return 0;}
            p=end;
            if(*p=='%'){ v*=ref/100.f; ++p; }
            else if(!strncmp(p,"dp",2)){v*=scale;p+=2;}
            else if(!strncmp(p,"px",2))p+=2;
            else if(!strncmp(p,"vw",2)){v*=w/100.f;p+=2;}
            else if(!strncmp(p,"vh",2)){v*=h/100.f;p+=2;}
        }
        --depth;
        return v;
    }
    float product(){
        float a=primary();
        while(good){
            if(take('*'))a*=primary();
            else if(take('/')){float b=primary();if(!b) good=false;else a/=b;}
            else break;
        }
        return a;
    }
    float sum(){
        float a=product();
        while(good){
            if(take('+'))a+=product();
            else if(take('-'))a-=product();
            else break;
        }
        return a;
    }
};
static List tokens(const Str& s,char sep=' ') {
    List out; int level=0;size_t a=0;
    for(size_t i=0;i<=s.size();i++){
        char c=s[i];
        if(c=='(') ++level;
        if(c==')') --level;
        if(i==s.size() || (!level && (c==sep || (sep==' ' && isspace((unsigned char)c))))){
            Str item=trim(s.substr(a,i-a));
            if(!item.empty()) out.push_back(item);
            a=i+1;
        }
    }
    return out;
}
static Str resolveVars(Str text,const Props& vars){
    size_t pos;
    for(int k=0;k<24 && (pos=text.find("var("))!=Str::npos;k++){
        int depth=1;size_t end=pos+4;
        for(;end<text.size() && depth;end++) {
            if(text[end]=='(')depth++;
            if(text[end]==')')depth--;
        }
        if(depth) return "";
        auto args=tokens(text.substr(pos+4,end-pos-5),',');
        if(args.empty())return "";
        Str replace=get(vars,args[0],args.size()>1?args[1]:"");
        if(text.size()+replace.size()>8192)return "";
        text.replace(pos,end-pos,replace);
    }
    return text.find("var(")==Str::npos?text:"";
}
static float seconds(const Str& value) {
    return clamp(number(value)*(value.find("ms")==Str::npos?1.f:.001f),0.f,600.f);
}
static Look blendLook(const Look& a,const Look& b,float f) {
    Look c; c.fg=mix(a.fg,b.fg,f);c.bg=mix(a.bg,b.bg,f);c.edge=mix(a.edge,b.edge,f);
    c.radius=a.radius+(b.radius-a.radius)*f;c.opacity=a.opacity+(b.opacity-a.opacity)*f;
    c.shift=a.shift+(b.shift-a.shift)*f; c.dx=a.dx+(b.dx-a.dx)*f;
    return c;
}
struct Motion {
    Str spec,ease;
    std::map<float,Look> stops;
    double epoch=0;
    float duration=0,delay=0,iterations=1;
    bool hold=false,alternate=false,reverse=false;
    Look sample(double now,const Look& base) const {
        if(stops.empty() || duration<=0 || now<epoch+delay)return base;
        double cycle=(now-epoch-delay)/duration;
        bool finished=iterations>=0 && cycle>=iterations;
        if(finished && !hold)return base;
        if(finished)cycle=iterations;
        double whole=floor(cycle);
        float frac=float(cycle-whole);
        if(finished && frac==0 && whole>0){--whole;frac=1;}
        if(reverse!=(alternate && fmod(whole,2.)>=1.)) frac=1-frac;
        auto right=stops.lower_bound(frac);
        if(right==stops.end())return stops.rbegin()->second;
        if(right==stops.begin())return right->second;
        auto left=std::prev(right);
        float f=(frac-left->first)/(right->first-left->first);
        if(ease=="ease-in")f=f*f;
        else if(ease=="ease-out")f=1-(1-f)*(1-f);
        else if(ease!="linear")f=f*f*(3-2*f);
        return blendLook(left->second,right->second,f);
    }
};
struct Line { std::wstring text; int width=0; };
struct Sprite { int id=-1,w=0,h=0; };
struct Region {
    int x,y,w,h;
    Region cut(Region b)const {
        int l=Max(x,b.x),t=Max(y,b.y);
        return {l,t,Max(0,Min(x+w,b.x+b.w)-l),Max(0,Min(y+h,b.y+b.h)-t)};
    }
    bool contains(int px,int py)const{return px>=x && py>=y && px<x+w && py<y+h;}
};
// ---> Chest-Software
