struct Tex{ComPtr<ID3D11Texture2D> t;ComPtr<ID3D11ShaderResourceView> s;ComPtr<ID3D11UnorderedAccessView> u;};
struct Gpu{
  ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
  ComPtr<ID3D11ComputeShader> unpack,diff,blurz,accum,prep,atrous,grain,develop,finish;ComPtr<ID3D11Buffer> cb1;Tex fin,y,c2;ComPtr<ID3D11Texture2D> sy,sc;UINT32 ow=0,oh=0;
  ComPtr<ID3D11Buffer> cb,raw;ComPtr<ID3D11ShaderResourceView> rawS;ComPtr<ID3D11SamplerState> lin;
  Tex cur,h[2],z,z1,z2,z3,f[2],v[2];Tex n[2];int k=0,out=0;Par p;bool spatial=true;
  Tex tex(int w,int hh,DXGI_FORMAT fm,bool ua=true){Tex t;D3D11_TEXTURE2D_DESC e{(UINT)w,(UINT)hh,1,1,fm,{1,0},D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE|(ua?D3D11_BIND_UNORDERED_ACCESS:0u),0,0};CK(d->CreateTexture2D(&e,0,&t.t));CK(d->CreateShaderResourceView(t.t.Get(),0,&t.s));if(ua)CK(d->CreateUnorderedAccessView(t.t.Get(),0,&t.u));return t;}
  ComPtr<ID3DBlob> comp(const std::string&s,const char*def,const char*e,const char*t){D3D_SHADER_MACRO m[]={{def,"1"},{0,0}};ComPtr<ID3DBlob> b,er;HRESULT r=D3DCompile(s.data(),s.size(),"shaders.hlsl",m,0,e,t,D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&b,&er);if(FAILED(r)){if(er)OutputDebugStringA((char*)er->GetBufferPointer());throw Fail{r,def};}return b;}
  void init(const std::string&src,bool warp){D3D_FEATURE_LEVEL fl=D3D_FEATURE_LEVEL_11_0;CK(D3D11CreateDevice(0,warp?D3D_DRIVER_TYPE_WARP:D3D_DRIVER_TYPE_HARDWARE,0,0,&fl,1,D3D11_SDK_VERSION,&d,0,&c));
    auto cs=[&](const char*n,ComPtr<ID3D11ComputeShader>&o){auto b=comp(src,n,"main","cs_5_0");CK(d->CreateComputeShader(b->GetBufferPointer(),b->GetBufferSize(),0,&o));};
    cs("UNPACK",unpack);cs("DIFF",diff);cs("BLURZ",blurz);cs("ACCUM",accum);cs("PREP",prep);cs("ATROUS",atrous);cs("GRAIN",grain);
    cs("DEVELOP",develop);cs("FINISH",finish);
    D3D11_BUFFER_DESC e{sizeof(Par),D3D11_USAGE_DEFAULT,D3D11_BIND_CONSTANT_BUFFER,0,0,0};CK(d->CreateBuffer(&e,0,&cb));
    e={RAWSZ,D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE,0,D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS,0};CK(d->CreateBuffer(&e,0,&raw));
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{};sd.Format=DXGI_FORMAT_R32_TYPELESS;sd.ViewDimension=D3D11_SRV_DIMENSION_BUFFEREX;sd.BufferEx.NumElements=RAWSZ/4;sd.BufferEx.Flags=D3D11_BUFFEREX_SRV_FLAG_RAW;CK(d->CreateShaderResourceView(raw.Get(),&sd,&rawS));
    D3D11_SAMPLER_DESC q{};q.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;q.AddressU=q.AddressV=q.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;CK(d->CreateSamplerState(&q,&lin));
    auto F=DXGI_FORMAT_R16G16B16A16_FLOAT;for(Tex*t:{&cur,&h[0],&h[1],&z,&z1,&z2,&z3,&f[0],&f[1],&v[0],&v[1]})*t=tex(W/2,H/2,F);for(auto&t:n)t=tex(W/2,H/2,DXGI_FORMAT_R32_FLOAT);
    fin=tex(W,H,F);D3D11_BUFFER_DESC q1{16,D3D11_USAGE_DEFAULT,D3D11_BIND_CONSTANT_BUFFER,0,0,0};CK(d->CreateBuffer(&q1,0,&cb1));}
  void run(ID3D11ComputeShader*s,std::vector<ID3D11ShaderResourceView*> in,std::vector<ID3D11UnorderedAccessView*> o,int gx=W/16,int gy=(H/2+7)/8){c->UpdateSubresource(cb.Get(),0,0,&p,0,0);c->CSSetConstantBuffers(0,1,cb.GetAddressOf());c->CSSetShader(s,0,0);
    c->CSSetUnorderedAccessViews(0,(UINT)o.size(),o.data(),0);c->CSSetShaderResources(0,(UINT)in.size(),in.data());c->CSSetSamplers(0,1,lin.GetAddressOf());c->Dispatch(gx,gy,1);
    ID3D11ShaderResourceView*z0[8]{};ID3D11UnorderedAccessView*u0[4]{};c->CSSetShaderResources(0,8,z0);c->CSSetUnorderedAccessViews(0,4,u0,0);}
  void frame(const BYTE*r){c->UpdateSubresource(raw.Get(),0,0,r,0,0);int o=k,w=1-k;
    run(unpack.Get(),{rawS.Get()},{cur.u.Get()});
    run(diff.Get(),{cur.s.Get(),h[o].s.Get(),n[o].s.Get()},{z.u.Get()});
    p.Step=1;run(blurz.Get(),{z.s.Get()},{z1.u.Get()});p.Step=3;run(blurz.Get(),{z1.s.Get()},{z2.u.Get()});p.Step=8;run(blurz.Get(),{z2.s.Get()},{z3.u.Get()});
    run(accum.Get(),{cur.s.Get(),h[o].s.Get(),n[o].s.Get(),z1.s.Get(),z2.s.Get(),z3.s.Get()},{h[w].u.Get(),n[w].u.Get()});
    run(prep.Get(),{h[w].s.Get(),n[w].s.Get()},{f[0].u.Get(),v[0].u.Get()});out=0;
    if(spatial)for(int l=0;l<5;l++){p.Level=(float)l;p.Step=(float)(1<<l);run(atrous.Get(),{f[out].s.Get(),v[out].s.Get()},{f[1-out].u.Get(),v[1-out].u.Get()});out=1-out;}
    if(spatial)run(grain.Get(),{h[w].s.Get(),f[out].s.Get()},{f[1-out].u.Get()}),out=1-out;
    k=w;p.First=0;p.Ratio=1;}
  // turn the denoised (or raw) data into the finished NV12 picture
  void render(bool rawView,Picture&o,UINT32 w,UINT32 hh){
    if(w!=ow||hh!=oh){ow=w;oh=hh;y=tex(w,hh,DXGI_FORMAT_R8_UNORM);c2=tex(w/2,hh/2,DXGI_FORMAT_R8G8_UNORM);for(int i=0;i<2;i++){D3D11_TEXTURE2D_DESC e;(i?c2:y).t->GetDesc(&e);e.Usage=D3D11_USAGE_STAGING;e.BindFlags=0;e.CPUAccessFlags=D3D11_CPU_ACCESS_READ;auto&s=i?sc:sy;s.Reset();CK(d->CreateTexture2D(&e,0,&s));}}
    float keep=p.Sharp;p.Raw=rawView;if(rawView)p.Sharp=0;run(develop.Get(),{cur.s.Get(),f[out].s.Get(),n[k].s.Get()},{fin.u.Get()},W/8,H/8);float q[4]={(float)w,(float)hh};c->UpdateSubresource(cb1.Get(),0,0,q,0,0);c->CSSetConstantBuffers(1,1,cb1.GetAddressOf());
    run(finish.Get(),{fin.s.Get()},{y.u.Get(),c2.u.Get()},(w/2+7)/8,(hh/2+7)/8);p.Sharp=keep;c->CopyResource(sy.Get(),y.t.Get());c->CopyResource(sc.Get(),c2.t.Get());o.w=w;o.h=hh;o.nv12.resize((size_t)w*hh*3/2);D3D11_MAPPED_SUBRESOURCE m;
    CK(c->Map(sy.Get(),0,D3D11_MAP_READ,0,&m));for(UINT32 i=0;i<hh;i++)memcpy(&o.nv12[(size_t)i*w],(BYTE*)m.pData+(size_t)i*m.RowPitch,w);c->Unmap(sy.Get(),0);
    CK(c->Map(sc.Get(),0,D3D11_MAP_READ,0,&m));for(UINT32 i=0;i<hh/2;i++)memcpy(&o.nv12[(size_t)w*hh+(size_t)i*w],(BYTE*)m.pData+(size_t)i*m.RowPitch,w);c->Unmap(sc.Get(),0);}
};
