// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    using Frames=std::map<float,Props>;
    std::map<Str,Frames> animations;
    std::map<Str,Sprite> images;
    IFileSystem* fileSystem=nullptr;
    Str directory;
    size_t pixels=0;
    ~View(){for(auto& pair:captures)if(pair.second.id>0 && surface())surface()->DestroyTextureID(pair.second.id);for(auto& pair:images) if(pair.second.id>0 && surface())surface()->DestroyTextureID(pair.second.id);}
    bool stylesheet(Str text,Str media="",int depth=0) {
        if(depth>8)return false;
        size_t i=0;
        while((i=text.find("/*",i))!=Str::npos){
            auto e=text.find("*/",i+2);if(e==Str::npos)return false;
            text.erase(i,e+2-i);
        }
        for(i=0;i<text.size();){
            if(panorama) {
                i=text.find_first_not_of(" \t\r\n",i);
                if(i==Str::npos) break;
                if(!text.compare(i,8,"@define ")) {
                    auto end=text.find(';',i);
                    if(end==Str::npos) return false;
                    auto def=trim(text.substr(i+8,end-i-8));
                    auto space=def.find_first_of(" \t\r\n");
                    if(space==Str::npos || def.size()>1024) return false;
                    defines[def.substr(0,space)]=trim(def.substr(space));
                    i=end+1; continue;
                }
            }
            auto b=text.find('{',i);
            if(b==Str::npos)return trim(text.substr(i)).empty();
            auto key=trim(text.substr(i,b-i));
            int level=1;size_t end=b+1;
            while(level && end<text.size()){
                if(text[end]=='{')level++;
                if(text[end]=='}')level--;
                end++;
            }
            if(level)return false;
            auto block=text.substr(b+1,end-b-2);
            i=end;
            if(!key.compare(0,6,"@media")){
                if(!stylesheet(block,media+" "+key.substr(6),depth+1))return false;
                continue;
            }
            if(!key.compare(0,10,"@keyframes")){
                auto name=trim(key.substr(10));
                auto& frames=animations[name];
                if(animations.size()>128)return false;
                size_t at=0;
                while(at<block.size()){
                    auto open=block.find('{',at);if(open==Str::npos)break;
                    auto close=block.find('}',open+1);if(close==Str::npos)return false;
                    for(auto& pct:split(block.substr(at,open-at),',')){
                        float x=pct=="from"?0.f:pct=="to"?1.f:clamp(number(pct)/100.f,0.f,1.f);
                        declarations(frames[x],block.substr(open+1,close-open-1));
                        if(frames.size()>128)return false;
                    }
                    at=close+1;
                }
                continue;
            }
            if(!key.empty() && key[0]=='@')continue;
            for(auto& selector:split(key,',')){
                if(rules.size()>=512) return false;
                Rule rule;
                rule.media=media;
                rule.parts=split(selector);
                for(auto& part:rule.parts) {
                    if(part[0]!='#' && part[0]!='.' && part[0]!=':' && part[0]!='*') rule.priority++;
                    for(char c:part) rule.priority+=c=='#'?100:(c=='.'||c==':')?10:0;
                }
                declarations(rule.style,block);
                rules.push_back(std::move(rule));
            }
        }
        return true;
    }
    bool mediaMatch(const Str& query)const {
        if(query.empty())return true;
        for(auto& branch:split(query,',')){
            bool ok=true;size_t start=0;
            while((start=branch.find('(',start))!=Str::npos){
                auto stop=branch.find(')',start);if(stop==Str::npos)return false;
                auto parts=split(branch.substr(start+1,stop-start-1),':');start=stop+1;
                if(parts.size()!=2)return false;
                if(parts[0]=="orientation"){ok&=parts[1]==(width>=height?"landscape":"portrait");continue;}
                int axis=parts[0].find("height")!=Str::npos?height:width;
                int limit=length(parts[1],axis);
                ok&=parts[0].find("min-")==0?axis>=limit:parts[0].find("max-")==0?axis<=limit:axis==limit;
            }
            if(ok)return true;
        }
        return false;
    }
// ---> Chest-Software
