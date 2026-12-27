// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    int length(const Str& s,int ref,int fallback=0)const{
        if(s.empty() || s=="auto")return fallback;
        Expression exp{s.c_str(),float(ref),scale,float(width),float(height)};
        float value=exp.sum(); exp.ws();
        if(!exp.good || *exp.p || !std::isfinite(value))return fallback;
        if(s.find_first_not_of("0123456789.+-")==Str::npos)value*=scale;
        return rounded(clamp(value,-32768.f,32768.f));
    }
    Look visuals(Look a,const Props& css)const{
        a.bg=color(get(css,"background-color"),a.bg);
        a.edge=color(get(css,"border-color"),a.edge);
        a.fg=color(get(css,"color"),a.fg);
        a.opacity=clamp(number(get(css,"opacity"),a.opacity),0.f,1.f);
        a.radius=float(length(get(css,"border-radius"),height,rounded(a.radius)));
        for(auto& fn:tokens(get(css,"transform"))){
            if(fn.size()<=12 || fn.back()!=')')continue;
            if(!fn.compare(0,11,"translateY("))a.shift=float(length(fn.substr(11,fn.size()-12),height));
            if(!fn.compare(0,11,"translateX("))a.dx=float(length(fn.substr(11,fn.size()-12),width));
        }
        return a;
    }
    void animate(Node& n,const Look& base,double now) {
        auto& m=n.motion;
        Str spec=get(n.css,"animation");
        if(spec.empty() || spec=="none"){m.spec.clear();m.stops.clear();return;}
        if(m.spec!=spec){m=Motion{}; m.spec=spec;m.epoch=now;}
        m.stops.clear();
        bool time=false;
        Str name;
        for(auto& part:tokens(spec)){
            if((isdigit((unsigned char)part[0]) || part[0]=='.') && part.back()=='s'){
                if(time)m.delay=seconds(part);else m.duration=seconds(part);
                time=true;
            } else if(part=="alternate")m.alternate=true;
            else if(part=="reverse")m.reverse=true;
            else if(part=="forwards" || part=="both")m.hold=true;
            else if(part=="infinite")m.iterations=-1;
            else if(part=="linear" || part.find("ease")==0)m.ease=part;
            else if(isdigit((unsigned char)part[0]))m.iterations=Max(0.f,number(part));
            else name=part;
        }
        auto found=animations.find(name);
        if(found==animations.end()) return;
        m.stops[0]=m.stops[1]=base;
        for(auto& step:found->second){
            Props props=step.second;for(auto& p:props)p.second=resolveVars(p.second,n.vars);
            m.stops[step.first]=visuals(base,props);
        }
    }
    std::vector<Line> lines(const Node& n,int available) const {
        std::vector<Line> out;
        if(available<=0)return out;
        auto& text=n.tag=="input"?n.attr.at("value"):n.text;
        if(text.empty())return out;
        bool wrap=n.tag!="input" && get(n.css,"white-space")!="nowrap";
        auto f=fontFor(n.font,n.weight,n.arial);
        wchar_t buffer[4096]={}; V_UTF8ToUnicode(text.c_str(),buffer,sizeof(buffer));
        int end=V_wcslen(buffer),start=0;
        while(start<end && out.size()<256){
            int pos=start,lastBreak=-1,extent=0;
            for(;pos<end;pos++){
                if(buffer[pos]=='\n')break;
                int advance=surface()->GetCharacterWidth(f,buffer[pos]);
                if(extent+advance>available && pos!=start)break;
                extent+=advance;
                if(buffer[pos]==' ') lastBreak=pos;
            }
            if(wrap && pos<end && buffer[pos]!='\n' && lastBreak>start)pos=lastBreak;
            Line line;
            line.text.assign(buffer+start,pos-start);
            int th=0; surface()->GetTextSize(f,line.text.c_str(),line.width,th);
            out.push_back(std::move(line));
            if(!wrap)break;
            start=pos;
            if(start<end && buffer[start]=='\n')++start;
            while(start<end && buffer[start]==' ')++start;
        }
        return out;
    }
    std::vector<int> tracks(Str spec,int size,int gap,int count)const{
        if(spec.find("repeat(")==0 && spec.back()==')'){
            auto args=tokens(spec.substr(7,spec.size()-8),',');
            if(args.size()==2){
                int times=clamp((int)number(args[0],1),1,128);spec.clear();
                while(times--)spec+=args[1]+" ";
            }
        }
        auto list=tokens(spec);
        if(list.empty()) list.resize(Max(count,1),"1fr");
        if(list.size()>1024)list.resize(1024);
        std::vector<int> result(list.size());
        int spare=size-(int(list.size())-1)*gap;
        float flex=0;
        for(size_t i=0;i<list.size();i++){
            auto& a=list[i];
            if(a=="auto")a="1fr";
            if(a.size()>2 && a.substr(a.size()-2)=="fr") flex+=Max(number(a),0.f);
            else {result[i]=Max(0,length(a,size));spare-=result[i];}
        }
        if(flex>0 && spare>0)for(size_t i=0;i<list.size();i++){
            auto& a=list[i];
            if(a.size()>2 && a.substr(a.size()-2)=="fr")result[i]=rounded(spare*Max(number(a),0.f)/flex);
        }
        return result;
    }
// ---> Chest-Software
