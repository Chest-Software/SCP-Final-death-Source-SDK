// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    Sprite& texture(const Str& key,int w,int h) {
        bool svg=V_striEndsWith(key.c_str(),".svg");
        bool gradient=key.find("gradient(")!=Str::npos;
        Str cacheKey=key;
        if(svg)cacheKey+=":"+std::to_string(w)+":"+std::to_string(h);
        auto found=images.find(cacheKey);
        if(found!=images.end()) return found->second;
        static Sprite empty;
        if(images.size()>=128 || pixels>=16777216)return empty;
        auto& img=images[cacheKey];
        std::vector<unsigned char> pixelsRGBA;
        if(gradient){
            bool radial=key.find("radial-")==0;
            auto parts=tokens(key.substr(key.find('(')+1,key.size()-key.find('(')-2),',');
            if(parts.size()<2 || parts.size()>32)return img;
            float angle=180.f;
            if(parts.front().find("deg")!=Str::npos || parts.front().find("to ")==0 || parts.front()=="circle"){
                auto direction=parts.front();parts.erase(parts.begin());
                angle=direction=="to right"?90:direction=="to left"?270:direction=="to bottom"?180:number(direction);
            }
            if(parts.size()<2)return img;
            float ax=sinf(angle*0.0174532925f),ay=-cosf(angle*0.0174532925f);
            float range=fabsf(ax)+fabsf(ay);
            if(range<0.001f)return img;
            std::vector<Color> colors;
            std::vector<float> stops;
            for(size_t i=0;i<parts.size();i++){
                auto values=tokens(parts[i]);
                if(values.empty())return img;
                colors.push_back(color(values.front()));
                stops.push_back(values.size()>1?number(values[1])*.01f:float(i)/(parts.size()-1));
            }
            w=h=256;
            pixelsRGBA.resize(w*h*4);
            for(int y=0;y<h;y++)for(int x=0;x<w;x++){
                float u=float(x)/255-.5f,v=float(y)/255-.5f;
                float pos=radial?sqrtf(2*(u*u+v*v)):.5f+(ax*u+ay*v)/range;
                size_t j=1;
                while(j+1<stops.size() && stops[j]<pos)++j;
                auto c=mix(colors[j-1],colors[j],clamp((pos-stops[j-1])/Max(0.0001f,stops[j]-stops[j-1]),0.f,1.f));
                auto p=&pixelsRGBA[(y*w+x)*4];p[0]=c.r();p[1]=c.g();p[2]=c.b();p[3]=c.a();
            }
        } else {
#ifdef _WIN32
            auto path=panorama?key:directory+key;
            Str bytes;
            bool valid=false;
            for(auto ext:{"png","jpg","jpeg","bmp","svg"}) if(V_striEndsWith(path.c_str(),ext)){
                valid=load(fileSystem,path,ext,bytes,true);break;
            }
            if(!valid)return img;
            w=clamp(w,1,2048);h=clamp(h,1,2048);
            if(!::SourceDocumentDecode(bytes.data(),(unsigned)bytes.size(),svg,w,h,pixelsRGBA)){
                Warning("[SourceUI] Cannot decode %s\n",path.c_str()); return img;
            }
#else
            return img;
#endif
        }
        if(pixels+w*h>16777216)return img;
        pixels+=w*h;
        img.id=surface()->CreateNewTextureID(true);img.w=w;img.h=h;
        surface()->DrawSetTextureRGBA(img.id,pixelsRGBA.data(),w,h,1,false);
        return img;
    }
    int screenX=0,screenY=0;
    struct BlurCache { int id=-1,width=0,height=0; double next=0; };
    std::map<int,BlurCache> captures;
    // Keep readback bounded even if the document spans a 4K display. Use a
    // separable sliding window so the work does not scale with blur radius.
    void backdrop(int index,int x,int y,int w,int h,int radius,float opacity) {
        if(!g_pMaterialSystem || radius<=0 || w<2 || h<2)return;
        auto s=surface();
        int sw,sh;s->GetScreenSize(sw,sh);
        Region src=Region{screenX+x,screenY+y,w,h}.cut({0,0,sw,sh});
        if(src.w<2 || src.h<2 || (!captures.count(index) && captures.size()>=8))return;
        auto& cache=captures[index];double now=Plat_FloatTime();
        int factor=Max(2,Max((src.w+383)/384,(src.h+255)/256));
        int bw=Max(1,src.w/factor),bh=Max(1,src.h/factor);
        if(cache.id>0 && (cache.width!=bw || cache.height!=bh)){
            s->DestroyTextureID(cache.id);cache.id=-1;
        }
        if(cache.id<0 || now>=cache.next){
            cache.next=now+.066;
            std::vector<unsigned char> a(bw*bh*4,255),b(a);
            Rect_t from{src.x,src.y,src.w,src.h},to{0,0,bw,bh};
            s->DrawFlushText();
            CMatRenderContextPtr ctx(g_pMaterialSystem);
            ctx->ReadPixelsAndStretch(&from,&to,a.data(),IMAGE_FORMAT_RGBA8888,bw*4);
            int r=Max(1,rounded(float(radius)/factor));
            for(int pass=0;pass<4;pass++){
                int count=pass%2?bw:bh,extent=pass%2?bh:bw,step=pass%2?bw:1;
                for(int line=0;line<count;line++)for(int c=0;c<3;c++){
                    int start=(pass%2?line:line*bw)*4+c;
                    auto at=[&](int q){return a[start+clamp(q,0,extent-1)*step*4];};
                    int sum=0;for(int q=-r;q<=r;q++)sum+=at(q);
                    for(int p=0;p<extent;p++){
                        b[start+p*step*4]=(unsigned char)(sum/(2*r+1));
                        sum+=int(at(p+r+1))-at(p-r);
                    }
                }
                a.swap(b);
            }
            for(size_t i=3;i<a.size();i+=4)a[i]=255;
            if(cache.id<0){
                cache.width=bw;cache.height=bh;cache.id=s->CreateNewTextureID(true);
                s->DrawSetTextureRGBA(cache.id,a.data(),bw,bh,1,false);
            } else s->DrawUpdateRegionTextureRGBA(cache.id,0,0,a.data(),bw,bh,IMAGE_FORMAT_RGBA8888);
        }
        s->DrawSetTexture(cache.id);s->DrawSetColor(255,255,255,rounded(255*opacity));
        s->DrawTexturedRect(src.x-screenX,src.y-screenY,src.x-screenX+src.w,src.y-screenY+src.h);
        s->DrawSetTexture(-1);
    }
    static void textured(int x,int y,int w,int h,int radius){
        int r=clamp(radius,0,Min(w,h)/2);
        if(!r){surface()->DrawTexturedRect(x,y,x+w,y+h);return;}
        Vertex_t v[36];int count=0;
        for(int corner=0;corner<4;corner++){
            float cx=float((corner==1 || corner==2)?w-r:r);
            float cy=float(corner>=2?h-r:r);
            for(int j=0;j<=8;j++){
                float a=(corner*8+j+16)*.19634954f;
                float u=cx+r*cosf(a),b=cy+r*sinf(a);
                v[count++].Init(Vector2D(x+u,y+b),Vector2D(u/w,b/h));
            }
        }
        surface()->DrawTexturedPolygon(count,v);
    }
    void paint(int i,double now,float alpha,int offsetX,int shift) {
        auto& n=nodes[i];
        if(!n.visible || n.w<=0 || n.h<=0)return;
        auto look=n.motion.sample(now,n.sample(now));
        alpha*=look.opacity;
        if(alpha<.002f)return;
        shift+=rounded(look.shift);offsetX+=rounded(look.dx);
        int x=n.x+offsetX,y=n.y+shift,w=n.w,h=n.h,r=rounded(look.radius);
        auto filter=get(n.css,"backdrop-filter");
        if(filter.size()>6 && filter.find("blur(")==0)
            backdrop(i,x,y,w,h,clamp(length(filter.substr(5,filter.size()-6),w),0,32),alpha);
        auto shadow=get(n.css,"box-shadow");
        if(!shadow.empty()) {
            auto a=tokens(shadow);
            if(a.size()==4) {
                int dx=length(a[0],w),dy=length(a[1],h),blur=clamp(length(a[2],h),0,48);
                auto c=color(a[3]);
                for(int k=3;k>=0;k--) {
                    int d=blur*k/3;
                    RoundedBox(r+d,x+dx-d,y+dy-d,w+2*d,h+2*d,fade(c,alpha*.25f));
                }
            }
        }
        // A square 1px stroke must not tint the whole interior of a translucent widget.
        if(n.border==1 && r==0){
            surface()->DrawSetColor(fade(look.edge,alpha));
            surface()->DrawOutlinedRect(x,y,x+w,y+h);
        } else if(n.border) RoundedBox(r,x,y,w,h,fade(look.edge,alpha));
        int b=n.border;
        RoundedBox(r-b,x+b,y+b,w-2*b,h-2*b,fade(look.bg,alpha));
        auto s=surface();
        // Match ISurface's alpha ramp for the original Source menu transitions.
        auto ramp=get(n.css,"-source-fade");
        if(!ramp.empty()){
            bool reverse=ramp=="left" || ramp=="top";
            int amount=clamp(int(255*alpha),0,255);
            s->DrawSetColor(look.fg.r(),look.fg.g(),look.fg.b(),255);
            s->DrawFilledRectFade(x,y,x+w,y+h,reverse?0:amount,reverse?amount:0,ramp=="left" || ramp=="right");
        }
        if(!n.image.empty()){
            auto& tex=texture(n.image,w,h);
            if(tex.id>0){
                int iw=w,ih=h,ix=x,iy=y;
                if(get(n.css,"object-fit")=="contain"){
                    float ratio=Min(float(w)/tex.w,float(h)/tex.h);
                    iw=rounded(ratio*tex.w);ih=rounded(ratio*tex.h);ix+=(w-iw)/2;iy+=(h-ih)/2;
                }
                s->DrawSetColor(255,255,255,rounded(255*alpha));s->DrawSetTexture(tex.id);
                textured(ix,iy,iw,ih,r);s->DrawSetTexture(-1);
            }
        }
        int l=0,t=0,right=0,bottom=0;bool disabled=false;
        bool scissor=n.clip && g_pMatSystemSurface;
        if(scissor){
            s->DrawFlushText();
            g_pMatSystemSurface->GetClippingRect(l,t,right,bottom,disabled);
            Region box{x+screenX,y+screenY,w,h};
            if(!disabled)box=box.cut({l,t,right-l,bottom-t});
            if(box.w<=0 || box.h<=0)return;
            g_pMatSystemSurface->DisableClipping(false);
            g_pMatSystemSurface->SetClippingRect(box.x,box.y,box.x+box.w,box.y+box.h);
        }
        int scroll=n.scroll;
        if(!n.rows.empty()){
            auto f=fontFor(n.font,n.weight,n.arial);
            auto align=get(n.css,"text-align",n.button()?"center":"left");
            int space=w-n.pad[3]-n.pad[1];
            int heightText=int(n.rows.size())*n.lineHeight;
            int top=y+n.pad[0]+Max(0,(h-n.pad[0]-n.pad[2]-heightText)/2)-scroll;
            s->DrawSetTextFont(f);s->DrawSetTextColor(fade(look.fg,alpha));
            auto textShadow=tokens(get(n.css,"text-shadow"));
            for(auto& line:n.rows){
                int left=x+n.pad[3]+(align=="center"?(space-line.width)/2:align=="right"?space-line.width:0);
                int baseline=top+(n.lineHeight-s->GetFontTall(f))/2;
                if(textShadow.size()==3 && !line.text.empty()){
                    s->DrawSetTextColor(fade(color(textShadow[2]),alpha));
                    s->DrawSetTextPos(left+length(textShadow[0],w),baseline+length(textShadow[1],h));
                    s->DrawPrintText(line.text.c_str(),int(line.text.size()));
                    s->DrawSetTextColor(fade(look.fg,alpha));
                }
                s->DrawSetTextPos(left,baseline);
                if(!line.text.empty())s->DrawPrintText(line.text.c_str(),int(line.text.size()));
                top+=n.lineHeight;
            }
        }
        for(int j:n.children)paint(j,now,alpha,offsetX,shift-scroll);
        if(scissor){
            s->DrawFlushText();
            g_pMatSystemSurface->SetClippingRect(l,t,right,bottom);
            g_pMatSystemSurface->DisableClipping(disabled);
        }
        if(n.limit>0){
            int size=Max(6,h*h/(h+n.limit));
            RoundedBox(2,x+w-4,y+(h-size)*scroll/n.limit,3,size,fade(look.fg,alpha*.55f));
        }
    }
    int hit(int i,int x,int y,double now,bool wheel=false) const {
        auto& n=nodes[i];
        if(!n.visible || get(n.css,"pointer-events")=="none" || n.attr.count("disabled"))return -1;
        auto look=n.motion.sample(now,n.sample(now));
        y-=rounded(look.shift);x-=rounded(look.dx);
        bool inside=Region{n.x,n.y,n.w,n.h}.contains(x,y);
        if(n.clip && !inside)return -1;
        if(!panorama || get(n.attr,"hittestchildren")!="false") {
            for(auto it=n.children.rbegin();it!=n.children.rend();++it){
                int j=hit(*it,x,y+n.scroll,now,wheel);
                if(j>=0) return !wheel && n.button() && !n.id.empty() &&
                    (!panorama || get(n.attr,"hittest")!="false") ? i : j;
            }
        }
        if(panorama && get(n.attr,"hittest")=="false") return -1;
        return inside && (wheel?n.limit>0:!n.id.empty())?i:-1;
    }
// ---> Chest-Software
