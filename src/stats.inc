// Per-frame measurements on the CPU: sensor noise, brightness changes, exposure and white balance. Samples part of the picture.
struct Stats{ std::vector<BYTE> prev; float K=1.45f,R2=6.7f; bool have=false; double lumaP=0; float grid[34][60][3];
  static int px(const BYTE*r,int x,int y){const BYTE*q=r+(size_t)y*2400+(x>>2)*5;return (q[x&3]<<2)|((q[4]>>((x&3)*2))&3);}
  void step(const BYTE*r,Par&p,float black){
    std::vector<float> rat;std::vector<std::pair<float,float>> mv; bool pv=prev.size()==(size_t)RAWSZ;
    for(int by=0;by<33;by++)for(int bx=0;bx<60;bx++){double s[4]{},sd[4]{},sq[4]{},sp[4]{};int cnt=0;
      for(int y=0;y<16;y+=2)for(int x=0;x<16;x+=2){cnt++;for(int c=0;c<4;c++){int X=bx*32+8+x+(c&1),Y=by*32+8+y+(c>>1);double a=px(r,X,Y),b=pv?px(prev.data(),X,Y):a;s[c]+=a;sp[c]+=b;sd[c]+=a-b;sq[c]+=(a-b)*(a-b);}}
      grid[by][bx][0]=(float)(s[3]/cnt-black);grid[by][bx][1]=(float)((s[1]+s[2])/2/cnt-black);grid[by][bx][2]=(float)(s[0]/cnt-black);
      if(pv){double a=(s[0]+s[1]+s[2]+s[3])/4/cnt-black,b=(sp[0]+sp[1]+sp[2]+sp[3])/4/cnt-black;if(b>6)rat.push_back((float)(a/b));
        for(int c=0;c<4;c++){double m=sd[c]/cnt,v=(sq[c]/cnt-m*m)*cnt/(cnt-1)/2,l=s[c]/cnt-black;if(m*m<9*2*v/cnt&&l<500)mv.push_back({(float)l,(float)v});}}}
    if(rat.size()>60){std::nth_element(rat.begin(),rat.begin()+rat.size()/2,rat.end());float q=rat[rat.size()/2];if(fabsf(q-1)>.03f)p.Ratio=std::clamp(q,.25f,4.f);}
    if(mv.size()>400){std::sort(mv.begin(),mv.end());int B=10;double sx=0,sy=0,sxx=0,sxy=0;for(int i=0;i<B;i++){size_t a=mv.size()*i/B,e=mv.size()*(i+1)/B;std::vector<float> v;double l=0;for(size_t j=a;j<e;j++){v.push_back(mv[j].second);l+=mv[j].first;}l/=(e-a);std::nth_element(v.begin(),v.begin()+v.size()/2,v.end());double m=v[v.size()/2]*1.01;sx+=l;sy+=m;sxx+=l*l;sxy+=l*m;}
      double den=B*sxx-sx*sx;if(den>1){double k=(B*sxy-sx*sy)/den,r0=(sy-k*sx)/B;k=std::clamp(k,.02,4.);r0=std::clamp(r0,.3,60.);float t=have?.08f:1.f;K+=(float)(k-K)*t;R2+=(float)(r0-R2)*t;have=true;}}
    p.K=K;p.Rd=sqrtf(R2);prev.assign(r,r+RAWSZ);}
  // brightness: follow what the camera's own picture shows, a touch brighter, but not below a dim-room level: that picture keeps darkening itself at night
  float isp=0;
  void see(const BYTE*nv,int st){double s=0;int n=0;for(int y=8;y<H;y+=16)for(int x=8;x<W;x+=16){double v=std::clamp((nv[(size_t)y*st+x]-16)/219.,0.,1.);s+=pow(v,2.2);n++;}isp=(float)(s/n);}
  float light=0; bool toned=false;   // the first frame starts at the right level
  void tone(Par&p,float bias,float maxBoost,bool snap){double s=0;for(int y=0;y<33;y++)for(int x=0;x<60;x++)s+=std::clamp(.2f*grid[y][x][0]*p.WbR+.7f*grid[y][x][1]+.1f*grid[y][x][2]*p.WbB,0.f,959.f)/959;s=std::max(s/(33*60),1e-4);
    light=(float)s;float want=(isp>0?std::max(1.25f*isp,.028f):.045f),g=std::clamp((float)(want/s),.7f,maxBoost)*bias;if(!toned){toned=true;p.Gain=g;return;}float far_=fabsf(logf(g/p.Gain));p.Gain*=powf(g/p.Gain,snap?.35f:far_>.7f?.2f:.08f);}
  // colour: steer white balance so our colours match the camera's own processed frame
  void wb(Par&p,const BYTE*nv,int st,bool snap){std::vector<float> a,b;for(int y=0;y<33;y++)for(int x=0;x<60;x++){float*g=grid[y][x];if(g[1]<2)continue;int X=x*32+16,Y=y*32+16;double yy=0,u=0,v=0;for(int j=-8;j<8;j+=4)for(int i=-8;i<8;i+=4){yy+=nv[(size_t)(Y+j)*st+X+i];const BYTE*q=nv+(size_t)st*H+(size_t)((Y+j)/2)*st+((X+i)&~1);u+=q[0];v+=q[1];}
      yy=(yy/16-16)/219;u=(u/16-128)/224;v=(v/16-128)/224;double R=yy+1.5748*v,G=yy-.1873*u-.4681*v,B=yy+1.8556*u;if(yy<.08||yy>.85||R<.03||B<.03||G<.03)continue;R=pow(R,2.2);G=pow(G,2.2);B=pow(B,2.2);
      double r=g[0]*p.WbR,gg=g[1],bb=g[2]*p.WbB,r2=1.668*r-.6047*gg-.0633*bb,g2=-.4641*r+1.6539*gg-.1899*bb,b2=-.0633*r-.7242*gg+1.7875*bb;if(r2<=.2||g2<=.2||b2<=.2)continue;a.push_back((float)((R/G)/(r2/g2)));b.push_back((float)((B/G)/(b2/g2)));}
    if(a.size()<60)return;auto med=[](std::vector<float>&v){std::nth_element(v.begin(),v.begin()+v.size()/2,v.end());return v[v.size()/2];};float e=snap?.5f:.04f;p.WbR=std::clamp(p.WbR*powf(med(a),e),.8f,3.5f);p.WbB=std::clamp(p.WbB*powf(med(b),e),.8f,3.5f);}
};
