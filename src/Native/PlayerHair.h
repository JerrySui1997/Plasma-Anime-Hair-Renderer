#pragma once
#include <Foundation/Math/Vec4.h>
#include <vector>
#include <cmath>

// One elastic guide per exported lock. Displacements are integrated in world space
// around the settled rest shape, then returned in the head frame for both GPU passes.
class PlayerHair {
  struct Frame {
    plVec3 center, axis[3];
    plVec3 Rotate(plVec3 p) const { return plVec3(axis[0].Dot(p),axis[1].Dot(p),axis[2].Dot(p)); }
    plVec3 Local(plVec3 p) const { return axis[0]*p.x+axis[1]*p.y+axis[2]*p.z; }
  };
  struct Particle {
    plVec3 rest,offset,velocity,carrier;
    std::vector<plVec4> stops;
    void Reset(){offset.SetZero();velocity.SetZero();carrier.SetZero();}
  };
  static plVec3 Limit(plVec3 x,float radius){
    const float length=x.GetLengthSquared();
    return length>radius*radius ? x*(radius/plMath::Sqrt(length)) : x;
  }
  static int Lock(float phase) {
    float q=-phase-1.f;
    if(q>=128.f && q<192.f)q-=128.f;
    return q>=0 && q<64 ? int(q) : -1;
  }
  // Reduce the support planes required by millions of strand samples to a
  // small set of limits per knot. Both ends must respect each interpolated limit.
  void Fit(const plVec4* mesh,int vertices,const plVec4* segments,int size,plVec3 head){
    constexpr int rings=24, sides=48, directions=(rings+1)*sides;
    plVec3 axis[directions];
    for(int j=0;j<=rings;j++)for(int i=0;i<sides;i++){
      const float v=(j-rings/2)*3.14159265f/rings,u=i*6.28318531f/sides;
      axis[j*sides+i]=plVec3(cosf(v)*cosf(u),cosf(v)*sinf(u),sinf(v));
    }
    for(int bone:{3,2}){
      float limit[directions];
      std::fill_n(limit,directions,-1.e6f);
      for(int i=0;i<vertices;i++){
        if(mesh[i*4+3].y!=bone)continue;
        const auto point=mesh[i*4].GetAsVec3()-head;
        if(bone==2 && point.z<-.18f)continue;
        for(int j=0;j<directions;j++)limit[j]=plMath::Max(limit[j],axis[j].Dot(point));
      }
      if(limit[0]<-1.e5f)continue;
      std::vector<int> cells(81*81*96,-1);
      std::vector<float> gaps(Nodes*directions,.04f);
      for(int i=0;i<size;i+=32){
        auto* path=segments+i*4;
        const int base=Lock(path[2].w)*9;
        for(int k=6*2;k<=64;k++){
          int index=k/2;
          plVec3 p=path[index*4-3].GetAsVec3();
          if(k%2)p=(p+path[index*4+1].GetAsVec3())*.5f;
          p-=head;
          if(bone==2 && p.z>.01f)continue;
          auto cell=[](float x,int bias,int top){return int(plMath::Clamp(std::nearbyint(200.f*x)+bias,0.f,float(top)));};
          int cx=cell(p.x,40,80),cy=cell(p.y,40,80),cz=cell(p.z,35,95);
          int& j=cells[(cz*81+cy)*81+cx];
          if(j<0){
            plVec3 sample((cx-40)*.005f,(cy-40)*.005f,(cz-35)*.005f);
            float d=-1.e6f;
            for(int m=0;m<directions;m++){
              float gap=axis[m].Dot(sample)-limit[m];
              if(gap>d){j=m;d=gap;}
            }
          }
          const float clearance=plMath::Max(0.f,axis[j].Dot(p)-limit[j]-.0022f);
          if(clearance>.036f)continue;
          for(int node=base+k/8;node<=base+(k+7)/8;node++){
            auto& gap=gaps[node*directions+j];
            gap=plMath::Min(gap,clearance);
          }
        }
      }
      for(int node=0;node<Nodes;node++)for(int m=0;m<directions;m++){
        const float gap=gaps[node*directions+m];
        if(gap<.04f)locks[node/9][node%9].stops.push_back(axis[m].GetAsVec4(gap));
      }
    }
  }
  struct Pair {int low,high; plVec3 axis; float slack;};
  std::vector<Pair> layers;
  void FitLayers(int size){
    layers.clear();
    // CombVela reserves all 64 channels, including separate fringe and undercoat guides.
    if(size!=38208*32 || std::find(count,count+64,0)!=count+64)return;
    if(count[40]!=352 || count[53]!=3*352 || count[18]!=2*256)return;
    auto rank=[](int i){
      if(i==40)return 0;
      if(i>=45 || i==3 || i==4 || i==9 || i==13 || i==14)return 1;
      if(i<15)return 4;
      return i==18 || i==19 || i==24 || i==28 || i==29 || i==34 || i==38 || i==39 || i>=41 ? 3 : 2;
    };
    for(int a=0;a<64;a++)for(int b=0;b<64;b++){
      if(!rank(a) || rank(a)>=rank(b))continue;
      for(int j=3;j<=7;j++){
        const auto low=locks[a][j].rest;
        auto axis=plVec3(low.x,low.y,0.f);
        if(axis.GetLengthSquared()<.001f)continue;
        axis.Normalize();
        float best=.035f*.035f;
        Pair match{};
        for(int k=3;k<=7;k++){
          const auto diff=locks[b][k].rest-low;
          const float gap=diff.Dot(axis);
          const float lateral=(diff-axis*gap).GetLengthSquared();
          if(gap<.001f || gap>.024f || lateral>=best)continue;
          best=lateral;
          match={9*a+j,9*b+k,axis,plMath::Max(.0001f,gap-.0025f)};
        }
        if(match.high)layers.push_back(match);
      }
    }
  }
  Frame previous;
  float extent=.036f,swingPeak=0;
  float lift[64][9]={};
  float freedom[64]={};
  int longLocks=0;
  static float Blend(float x){
    x=plMath::Clamp(x,0.f,1.f);
    return x*x*(3-2*x);
  }
  // Clear the sleeve along a stable direction so contact can't flip a curl across the arm.
  static float SleeveLift(plVec3 p,plVec3 axis,const plVec3* arm){
    float amount=0;
    for(int bone=0;bone<2;bone++){
      const auto dir=arm[bone+1]-arm[bone];
      const float length=plMath::Max(.0001f,dir.GetLengthSquared());
      const auto start=p-arm[bone];
      const auto closest=start-dir*plMath::Clamp(start.Dot(dir)/length,0.f,1.f);
      // Vela's sleeve radii plus the thickness of the moving bundle.
      const float radius=(bone==0?.061f:.045f)+.025f;
      if(closest.GetLengthSquared()>radius*radius)continue;
      for(int pass=0;pass<4;pass++){
        auto d=start+axis*amount;
        d-=dir*plMath::Clamp(d.Dot(dir)/length,0.f,1.f);
        const float dot=d.Dot(axis);
        const float move=plMath::Sqrt(plMath::Max(0.f,radius*radius-d.GetLengthSquared()+dot*dot))-dot;
        if(move<.0001f)break;
        amount=plMath::Min(.112f,amount+move);
      }
    }
    return amount;
  }
  // Keep the roots head-bound and carry the lengths in chest space below the collar.
  void Drape(const Frame& now,const plVec4* rows,plVec4* output,const plVec4* joints,bool reset,float dt,bool external){
    extent=.036f;
    if(!longLocks)return;
    const Frame torso{now.center,{rows[6].GetAsVec3(),rows[7].GetAsVec3(),rows[8].GetAsVec3()}};
    plVec3 arms[6];
    if(joints)for(int n=0;n<6;n++){
      const auto x=joints[n+4].GetAsVec3().GetAsVec4(1);
      const auto r=rows+3*(n+4);
      arms[n]=torso.Local(plVec3(r[0].Dot(x),r[1].Dot(x),r[2].Dot(x))-now.center);
    }
    const float rotation=plMath::Sqrt((now.axis[0]-torso.axis[0]).GetLengthSquared()+
      (now.axis[1]-torso.axis[1]).GetLengthSquared());
    const float clearance=plMath::Clamp((rotation-.1f)*.015f,0.f,.012f);
    for(int i=0;i<64;i++){
      const auto* chain=locks[i];
      if(!count[i] || chain[8].rest.z>-.16f)continue;
      auto* motion=output+9*i;
      for(int k=1;k<=8;k++){
        const auto p=chain[k].rest;
        const float blend=Blend((.02f-p.z)/.14f);
        if(!blend)continue;
        auto shift=motion[k].GetAsVec3();
        const auto swing=torso.Local(now.Rotate(shift));
        if(rotation>.0001f)shift+=(now.Local(torso.Rotate(p))-p)*blend;
        const float side=p.y<0?-1.f:1.f;
        const float chestGap=side>0?plMath::Min(.006f,fabsf(swing.x)*.4f):0.f;
        const float inward=plMath::Max(0.f,clearance+chestGap-side*swing.y);
        if(inward>0)shift+=now.Local(torso.Rotate(plVec3(0,side*inward*blend,0)));
        motion[k]=shift.GetAsVec4(external?side*blend:0.f);
      }
      if(joints){
        const float front=chain[8].rest.y>0?1.f:-1.f;
        const float side=chain[5].rest.x>0?1.f:-1.f;
        const auto sleeve=arms+(side>0?0:3);
        // Slide across a raised sleeve. Ease toward forward as the elbow moves across the chest.
        const float breadth=plMath::Max(.04f,sleeve[0].x*side);
        const float tuck=Blend((sleeve[1].x*side/breadth-.2f)/.6f);
        const auto axis=plVec3((front>0?-2.45f*tuck:-.42f)*side,front,0).GetNormalized();
        float push[9]={};
        auto lastPoint=torso.Local(now.Rotate(chain[0].rest));
        for(int k=1;k<=8;k++){
          const auto p=torso.Local(now.Rotate(chain[k].rest+motion[k].GetAsVec3()));
          if(p.z<=-.02f){
            push[k]=SleeveLift(p,axis,sleeve);
            // Long guides can cross a moving sleeve between two clear knots.
            const float between=SleeveLift((p+lastPoint)*.5f,axis,sleeve);
            push[k]=plMath::Max(push[k],between);
            push[k-1]=plMath::Max(push[k-1],between);
          }
          lastPoint=p;
        }
        // Follow a closing arm immediately, then ease the bundle back onto the shoulder.
        for(int k=1;k<=8;k++){
          float m=0;
          for(int j=1;j<=8;j++)m=plMath::Max(m,push[j]*plMath::Max(0.f,1-.42f*float(abs(k-j))));
          m*=Blend((.03f-chain[k].rest.z)/.117f);
          auto& prior=lift[i][k];
          prior=reset?m:plMath::Max(m,prior-1.1f*dt);
          if(prior>0)motion[k]+=now.Local(torso.Rotate(axis*prior)).GetAsVec4(0);
        }
      }
      for(int k=1;k<=8;k++)extent=plMath::Max(extent,motion[k].GetAsVec3().GetLength()+(external?.036f:0.f));
    }
  }
  float last=-1.f;
  int count[64]={};
  Particle locks[64][9];
  bool ready=false;
public:
  static constexpr int Nodes=64*9;
  float Extent() const {return extent;}
  float SwingPeak() const {return swingPeak;}
  int LongLocks() const {return longLocks;}
  bool HasGuide(int i) const {return ready && count[i]>0;}
  plVec3 GuideRest(int node) const {return locks[node/9][node%9].rest;}
  const std::vector<plVec4>& GuideStops(int node) const {return locks[node/9][node%9].stops;}
  size_t LayerPairs() const {return layers.size();}
  float LayerError(const plVec4* pose) const {
    float error=0;
    for(const auto& pair:layers){
      const auto delta=(pose[pair.low]-pose[pair.high]).GetAsVec3();
      error=plMath::Max(error,delta.Dot(pair.axis)-pair.slack);
    }
    return error;
  }

  bool Build(const plVec4* mesh,int vertices,const plVec4* segments,int size,plVec3 head){
    last=-1.f;ready=false;longLocks=0;
    for(int i=0;i<64;i++){
      count[i]=0;
      for(auto& p:locks[i]){p.rest.SetZero();p.stops.clear();p.Reset();}
    }
    if(!size || size%32)return false;
    for(int i=0;i<size;i+=32){
      auto* s=segments+i*4;
      const int id=Lock(s[2].w);
      if(id<0)return false;
      for(int k=1;k<32;k++){
        if(s[k*4+2].w!=s[2].w || s[k*4].GetAsVec3()!=s[k*4-3].GetAsVec3())return false;
      }
      count[id]++;
      for(int k=0;k<9;k++)
        locks[id][k].rest+=(k==8?s[125]:s[16*k]).GetAsVec3()-head;
    }
    for(int i=0;i<64;i++)if(count[i]){
      for(auto& p:locks[i])p.rest/=float(count[i]);
      const auto tip=locks[i][8].rest;
      freedom[i]=0;
      if(tip.z<=-.16f){
        longLocks++;
        float length=0;
        for(int k=1;k<=8;k++)length+=(locks[i][k].rest-locks[i][k-1].rest).GetLength();
        // Allow more swing as the ends clear the shoulders. Front curls rest on the chest.
        const float drop=tip.y>0?.08f:Blend((-tip.z-.16f)/.18f);
        freedom[i]=Blend((length-.30f)/.38f)*drop;
      }
    }
    Fit(mesh,vertices,segments,size,head);
    FitLayers(size);
    return ready=true;
  }
  void Invalidate(){last=-1.f;}

  bool Step(const plVec4* rows,plVec3 center,plVec4* output,const plVec4* joints=nullptr,bool external=false){
    if(!ready)return false;
    Frame now{center,{rows[9].GetAsVec3(),rows[10].GetAsVec3(),rows[11].GetAsVec3()}};
    const float time=rows[48].w, dt=time-last;
    const bool reset=last<0 || dt<0 || dt>.125f || (center-previous.center).GetLengthSquared()>.95f ||
      previous.axis[0].Dot(now.axis[0])<-.5f;
    swingPeak=0;
    if(external){
      std::fill_n(output,Nodes,plVec4::MakeZero());
      Drape(now,rows,output,joints,reset,dt,true);
      previous=now;last=time;
      return true;
    }
    const int steps=plMath::Clamp(int(plMath::Ceil(dt*120.f-.0001f)),1,16);
    const float h=dt/steps;
    for(int i=0;i<64;i++){
      if(!count[i])continue;
      auto& chain=locks[i];
      const float softness=i<15?.38f:(i==40?.58f:1.f);
      const float flex=freedom[i];
      const float variation=float(i*7%11);
      const float frequency=plMath::Lerp((25.f+variation*.62f)/plMath::Sqrt(softness),11.5f+variation*.48f,flex);
      const float damping=(1.08f-.12f*flex)*frequency;
      const float travel=plMath::Lerp(.036f*softness,.108f,flex);
      if(reset){
        for(auto& p:chain)p.Reset();
      }else if(dt>0.f){
        plVec3 drive[9];
        for(int k=1;k<=8;k++){
          auto& p=chain[k];
          const float fraction=k*.125f;
          const plVec3 speed=Limit((center-previous.center+now.Rotate(p.rest)-previous.Rotate(p.rest))/dt,14.f);
          // Inertia at starts and turns, air drag at steady speed, gravity relative to the baked pose.
          const plVec3 inertia=Limit(p.carrier-speed,1.25f)/dt;
          const plVec3 tilt=(now.Rotate(plVec3::MakeAxisZ())-plVec3::MakeAxisZ())*9.81f;
          const float weight=fraction*(fraction+.42f*flex*(1.f-fraction));
          drive[k]=(inertia*(.52f+.24f*flex)-speed*(2.35f+.65f*flex)+tilt)*weight;
          p.carrier=speed;
        }
        for(int step=0;step<steps;step++){
          for(int k=1;k<=8;k++){
            auto& p=chain[k];
            plVec3 bend=chain[k-1].offset-p.offset;
            if(k<8)bend+=chain[k+1].offset-p.offset;
            p.velocity+=(drive[k]+bend*670.f-p.offset*(frequency*frequency)-p.velocity*damping)*h;
          }
          for(int k=1;k<=8;k++){
            auto& p=chain[k];
            const float fraction=k*.125f;
            plVec3 x=now.Local(p.offset+p.velocity*h);
            const auto restLink=p.rest-chain[k-1].rest;
            auto link=restLink+x-now.Local(chain[k-1].offset);
            const float span=link.GetLength();
            if(span>.0001f)x+=link*((restLink.GetLength()/span-1.f)*.75f);
            for(int pass=0;pass<3;pass++){
              bool changed=false;
              for(const plVec4& plane:p.stops){
                auto n=plane.GetAsVec3();
                const float gap=n.Dot(x)+plane.w;
                if(gap<0){x-=n*gap;changed=true;}
              }
              if(!changed)break;
            }
            const auto next=now.Rotate(Limit(x,travel*fraction*fraction));
            p.velocity=(next-p.offset)/h;
            p.offset=next;
          }
        }
      }
      for(int k=0;k<=8;k++)output[i*9+k]=now.Local(chain[k].offset).GetAsVec4(0);
    }
    // Shrinking only the closing offsets preserves every convex contact limit.
    if(!reset && dt>0 && !layers.empty()){
      for(int pass=0;pass<3;pass++)for(const auto& pair:layers){
        auto& a=output[pair.low];
        auto& b=output[pair.high];
        const float da=a.GetAsVec3().Dot(pair.axis), db=b.GetAsVec3().Dot(pair.axis);
        if(da-db<=pair.slack)continue;
        const float f=pair.slack/(da-db);
        if(da>0)a*=f;
        if(db<0)b*=f;
      }
      for(int i=0;i<Nodes;i++){
        auto& p=locks[i/9][i%9];
        const auto corrected=now.Rotate(output[i].GetAsVec3());
        p.velocity+=(corrected-p.offset)/dt;
        p.offset=corrected;
        output[i]=now.Local(p.offset).GetAsVec4(0);
      }
    }
    for(int i=0;i<64;i++)if(count[i])swingPeak=plMath::Max(swingPeak,output[i*9+8].GetAsVec3().GetLength());
    Drape(now,rows,output,joints,reset,dt,false);
    previous=now;last=time;
    return true;
  }
};
