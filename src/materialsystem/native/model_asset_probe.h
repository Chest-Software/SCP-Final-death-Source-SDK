// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
// Standalone functional acceptance. Receives trusted, bounded Source model geometry
// prepared with the public SDK asset format. No game client or StudioRender is loaded.
static bool realVehicleGeometry(IMaterialSystem* ms, const wchar_t* output)
{
    CHECK(_setmode(_fileno(stdin),_O_BINARY)!=-1);
    auto read = [](void* dest,size_t bytes) { return !!std::cin.read(static_cast<char*>(dest),bytes); };
    uint32_t groups=0; CHECK(read(&groups,sizeof groups) && groups>0 && groups<256);
    int w,h;ms->GetBackBufferDimensions(w,h); CHECK(w==320 && h==240);
    auto* ctx=ms->GetRenderContext();CHECK(ctx);
    ms->BeginFrame(.016f);ctx->BeginRender();ctx->Viewport(0,0,w,h);
    const unsigned char bg[3]={24,39,57};
    ctx->ClearColor3ub(bg[0],bg[1],bg[2]);ctx->ClearBuffers(true,true,true);
    for(auto mode:{MATERIAL_MODEL,MATERIAL_VIEW,MATERIAL_PROJECTION}){ctx->MatrixMode(mode);ctx->LoadIdentity();}
    Vector4D cube[6];
    for(int k=0;k<6;++k){const float l=k==4?.92f:k==5?.27f:.65f;cube[k].Init(l,l,l,1.f);}
    ctx->SetAmbientLightCube(cube);ctx->SetNumBoneWeights(0);
    uint64_t triangles=0;
    for(uint32_t group=0;group<groups;++group)
    {
        uint32_t n,i,len; CHECK(read(&n,4)&&read(&i,4)&&read(&len,4)&&n>0&&n<=65535&&i>=3&&i<=1000000&&i%3==0&&len>0&&len<256);
        std::string name(len,'\0');CHECK(read(name.data(),len));
        CHECK(name=="models/airboat/airboat001" || name=="models/airboat/airboat_blur02");
        std::vector<std::array<float,8>> v(n);std::vector<uint16_t> idx(i);
        CHECK(read(v.data(),sizeof(v[0])*n) && read(idx.data(),2*i));
        for(auto elem:idx) CHECK(elem<n);
        auto* mat=ms->FindMaterial(name.c_str(),TEXTURE_GROUP_MODEL);
        CHECK(mat && mat->IsVertexLit() && !mat->IsErrorMaterial() && mat->GetMappingWidth()>4 && mat->GetMappingHeight()>4);
        std::printf("Real model material: %s (%s), %dx%d, %u vertices, %u triangles\n",name.c_str(),mat->GetShaderName(),mat->GetMappingWidth(),mat->GetMappingHeight(),n,i/3);
        ctx->Bind(mat);auto* mesh=ctx->CreateStaticMesh(mat->GetVertexFormat(),TEXTURE_GROUP_MODEL,mat);CHECK(mesh);
        mesh->SetPrimitiveType(MATERIAL_TRIANGLES);
        MeshDesc_t d{};mesh->LockMesh(n,i,d);
        CHECK(d.m_pPosition && d.m_VertexSize_Position>=12 && d.m_pNormal && d.m_VertexSize_Normal>=12 && d.m_pTexCoord[0] && d.m_VertexSize_TexCoord[0]>=8 && d.m_pIndices);
        for(uint32_t j=0;j<n;++j)
        {
            auto copy=[&](void* to,int stride,int offset,int size){std::memcpy(static_cast<char*>(to)+size_t(j)*stride,v[j].data()+offset,size);};
            copy(d.m_pPosition,d.m_VertexSize_Position,0,12);copy(d.m_pNormal,d.m_VertexSize_Normal,3,12);copy(d.m_pTexCoord[0],d.m_VertexSize_TexCoord[0],6,8);
        }
        for(uint32_t j=0;j<i;++j)d.m_pIndices[j]=idx[j]+d.m_nFirstVertex;
        mesh->UnlockMesh(n,i,d);mesh->Draw(0,i);ctx->DestroyStaticMesh(mesh);
        triangles+=i/3;
    }
    std::vector<unsigned char> rgb(size_t(w)*h*3);ctx->ReadPixels(0,0,w,h,rgb.data(),IMAGE_FORMAT_RGB888);
    std::array<bool,4096> bins{};int changed=0,distinct=0;
    for(size_t p=0;p<rgb.size();p+=3)
    {
        if(!std::memcmp(rgb.data()+p,bg,3))continue;
        ++changed;unsigned bin=((rgb[p]>>4)<<8)|((rgb[p+1]>>4)<<4)|(rgb[p+2]>>4);
        if(!bins[bin]){bins[bin]=true;++distinct;}
    }
    std::ofstream out(std::filesystem::path(output),std::ios::binary);
    out<<"P6\n"<<w<<" "<<h<<"\n255\n";out.write(reinterpret_cast<const char*>(rgb.data()),rgb.size());CHECK(out.good());
    ctx->EndRender();ctx->Release();ms->EndFrame();ms->SwapBuffers();
    std::printf("Real vehicle native rendering: %llu triangles, %d changed pixels, %d quantized RGB colors\n",static_cast<unsigned long long>(triangles),changed,distinct);
    CHECK(triangles>=1000 && changed>1000 && distinct>=12);return true;
}
