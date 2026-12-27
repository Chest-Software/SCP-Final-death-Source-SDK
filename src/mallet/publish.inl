// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    struct MapUI {
        B client,html,css;
        bool any()const{return !client.isEmpty()||!html.isEmpty()||!css.isEmpty();}
    } assets;
    bool publishUI=false;
    QString prepareUI(QString base,MapUI &result){
        result={};
        B *fields[]={&result.client,&result.html,&result.css};
        for(int i=0;i<3;++i){
            QFile file(base+suffixes[i+1]);
            if(!file.exists())continue;
            if(!file.open(QIODevice::ReadOnly))return file.fileName()+" — файл недоступен";
            auto &data=*fields[i];data=file.read(i?262145:2097153);
            if(data.size()>(i?262144:2097152)||data.contains('\0')||file.error()!=QFile::NoError)
                return file.fileName()+" — нужен текст до "+(i?"256 КБ":"2 МБ");
            if(data.startsWith("\xef\xbb\xbf"))data.remove(0,3);
        }
        return validateUI(base,result);
    }
    QString validateUI(QString base,MapUI &result){
        for(auto data:{result.html,result.css})if(data.contains('\0')||data.size()>262144)return "Для HTML и CSS нужен текст до 256 КБ";
        if(!result.client.isEmpty()){
            auto issue=checkLua(game,result.client);
            if(!issue.isEmpty())return "Клиент Lua · "+issue;
        }
        if(!result.html.isEmpty()&&(!result.html.contains("<body")||!result.html.contains("</body>")))
            return "HTML карты должен содержать <body> и </body>";
        if(!result.css.isEmpty()&&!result.html.isEmpty()){
            B file=QFileInfo(base).fileName().toUtf8()+".css";
            result.html.replace("href=\""+file+"\"","href=\"style.css\"");
            result.html.replace("href='"+file+"'","href='style.css'");
            if(!result.html.contains("href=\"style.css\"")&&!result.html.contains("href='style.css'"))result.html.prepend("<link rel=\"stylesheet\" href=\"style.css\">\n");
            if(result.html.size()>262144)return "HTML с подключённым CSS превышает 256 КБ";
        }
        if(result.css.isEmpty()&&(result.html.contains("href=\"style.css\"")||result.html.contains("href='style.css'")))
            result.css="/* Empty map stylesheet */";
        return {};
    }
    bool installUI(QString root,QString name,const MapUI &bundle){
        if(!QRegularExpression("^[a-zA-Z0-9_][a-zA-Z0-9_-]{0,62}$").match(name).hasMatch())return false;
        QString loader=root+"/lua/game/client/mallet_"+name+".lua";
        QString approved=root+"/lua/mallet/"+name+".client.approved";
        QString dir=root+"/ui/maps/"+name+"/";
        B marker="-- Mallet client bridge v1\n";
        if(QFile::exists(loader)&&!readFile(loader).startsWith(marker))return false;
        if(!bundle.any()&&!QFile::exists(loader)&&!QFile::exists(approved))return true;
        if(!QDir().mkpath(dir)||!QDir().mkpath(root+"/lua/game/client")||!QDir().mkpath(root+"/lua/mallet"))return false;
        QString client=root+"/lua/mallet/"+name+".client.lua";
        if(!QDir().mkpath(root+"/maps"))return false;
        B script=marker+R"lua(local expected = "__MAP__"
local source = debug.getinfo(1,"S").source:gsub("\\","/")
local root = source:match("^@(.+)/[^/]+/[^/]+/[^/]+/[^/]+$")
local function read(path)
    local f = io.open(path,"rb")
    if not f then return end
    local text = f:read(2097153)
    f:close()
    return text
end
hook.add("LevelInitPreEntity","Mallet.UI."..expected,function(name)
    if not name or name:lower() ~= expected:lower() or not root then return end
    local path = root.."/lua/mallet/"..expected..".client.lua"
    local code = read(path)
    if not code or #code>2097152 or code:byte(1)==27 or code~=read(root.."/lua/mallet/"..expected..".client.approved") then
        print("[Mallet] Client script changed or missing: "..expected)
        return
    end
    local run,err=loadstring(code,"@"..path)
    if not run then print("[Mallet] "..tostring(err)) return end
    local dir="ui/maps/"..expected.."/"
    local ok,reason=pcall(run,{name=expected,dir=dir,html=dir.."index.html",css=dir.."style.css"})
    if not ok then print("[Mallet] "..tostring(reason)) end
end)
)lua";
        script.replace("__MAP__",name.toUtf8());
        auto put=[](QString file,const B &data){
            return data.isEmpty()?(!QFile::exists(file)||QFile::remove(file)):saveFile(file,data);
        };
        // An empty approval disables the previous script during a partial update.
        if(!QFile::exists(approved)){
            for(QString dest:{client,dir+"index.html",dir+"style.css"})if(QFile::exists(dest))return false;
        }
        return saveFile(approved,{})&&put(dir+"style.css",bundle.css)&&put(dir+"index.html",bundle.html)
            &&put(client,bundle.client)&&put(loader,bundle.client.isEmpty()?B():script)&&put(approved,bundle.any()?(bundle.client.isEmpty()?B("no-client"):bundle.client):B());
    }
    bool publish(const QString &root,const QString &name,const B &bsp,const B &code){
        if(!QRegularExpression("^[a-zA-Z0-9_][a-zA-Z0-9_-]{0,62}$").match(name).hasMatch())return false;
        auto bridge=db->files.value("mallet/bridge.lua").read(65536);if(bridge.isEmpty())return false;
        bridge.replace("__MAP__",name.toUtf8());
        QDir dir(root);if(!dir.mkpath("lua/mallet")||!dir.mkpath("lua/game/server")||!dir.mkpath("maps"))return false;
        QString loader=root+"/lua/game/server/mallet_"+name+".lua",dst=root+"/maps/"+name;
        B previous=readFile(loader);
        if(QFile::exists(loader)&&previous!=bridge&&!previous.startsWith("-- Mallet server bridge ")&&
            !(previous.startsWith("-- Copyright")&&previous.contains("-- Mallet server bridge installed per published map.")))return false;
        return installUI(root,name,assets)&&saveFile(dst+".bsp",bsp)&&saveFile(dst+".lua",code)&&saveFile(loader,bridge)&&saveFile(root+"/lua/mallet/"+name+".approved",code);
    }
// ---> Chest-Software
