// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    // Text Panorama layouts share the document tree, cascade and event queue.
    bool panorama=false;
    size_t bytes=0,markupBytes=0;
    Props defines;

    bool readMenuModules(Str& program,Str& css) {
        Str manifest;
        if(!load(fileSystem,"panorama/scripts/sourceui/menu.txt","txt",manifest,false,true) ||
           !load(fileSystem,"panorama/styles/sourceui.css","css",css,false,true)) return false;
        auto names=split(manifest,'\n');
        if(names.empty() || names.size()>64) return false;
        for(const auto& name:names) {
            Str text;
            if(name.find("scripts/")!=0 || !load(fileSystem,"panorama/"+name,"js",text,false,true)) {
                Warning("[SourceUI] Cannot load Panorama module %.200s\n",name.c_str());
                return false;
            }
            if(program.size()+text.size()>1024*1024) return false;
            program+="\n;\n";
            program+=text;
        }
        return true;
    }

    Str resource(const Str& file,Str src) const {
        Str base=file.substr(0,file.rfind('/')+1);
        for(const char* prefix:{"file://{resources}/","s2r://panorama/"}) {
            if(src.compare(0,strlen(prefix),prefix)) continue;
            src.erase(0,strlen(prefix));
            auto layout=directory.find("/layout/");
            base=layout==Str::npos?directory:directory.substr(0,layout+1);
            break;
        }
        for(const char* ext:{".vxml",".vcss",".vsvg",".vpng"}) {
            if(V_striEndsWith(src.c_str(),ext)) src.erase(src.size()-strlen(ext)+1,1);
        }
        return base+src;
    }
    bool includeSheet(const Str& path,const Str& src) {
        Str css;
        if(!load(fileSystem,resource(path,src),"css",css) || (bytes+=css.size())>512*1024) return false;
        if(!css.compare(0,3,"\xef\xbb\xbf")) css.erase(0,3);
        return stylesheet(css);
    }
    void panoramaStyle(Node& n) {
        auto& css=n.css;
        for(auto& item:css) {
            auto it=defines.find(item.second);
            if(it!=defines.end()) item.second=it->second;
        }
        if(get(n.attr,"visible")=="false" || get(css,"visibility")=="collapse" ||
           get(css,"visibility")=="hidden") css["display"]="none";
        if(get(n.attr,"scaling")=="stretch-to-fit-preserve-aspect") css["object-fit"]="contain";
        if(css.count("transition-duration") && !css.count("transition")) {
            Str duration=css["transition-duration"];
            if(!duration.empty() && duration.front()=='.') duration="0"+duration;
            css["transition"]="all "+duration+" "+get(css,"transition-timing-function","ease");
        }
        if(n.parent<0) return;
        auto flow=get(nodes[n.parent].css,"flow-children");
        bool row=flow=="right";
        if(!row && flow!="down") {
            auto pos=split(get(css,"position"));
            css["position"]="absolute";
            if(pos.size()>=2) { css["left"]=pos[0]; css["top"]=pos[1]; }
            if(n.tag!="Label" && !n.button()) css.emplace("height","100%");
            if(get(css,"horizontal-align")=="center" && n.tag=="Label" && !css.count("width"))
                css.emplace("text-align","center");
        } else {
            auto align=get(css,row?"vertical-align":"horizontal-align");
            if(align=="center") css["align-self"]="center";
            if(align=="bottom" || align=="right") css["align-self"]="flex-end";
            Str axis=row?"width":"height";
            auto size=get(css,axis);
            if(!size.compare(0,12,"fill-parent(")) {
                css["flex-grow"]=size.substr(12);
                css.erase(axis);
            }
        }
    }
// ---> Chest-Software
