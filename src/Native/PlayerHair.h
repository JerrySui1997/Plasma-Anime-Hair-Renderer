#pragma once
#include <Foundation/Math/Vec4.h>
#include <Foundation/SimdMath/SimdVec4f.h>
#include <algorithm>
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
    float radius=0,span=0,stiffness=0;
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
    // Test four adjacent directions together, keeping the scalar dot product order and first tie.
    struct Axes {
      plSimdVec4f x,y,z,limit;
      plSimdVec4f Project(plVec3 p) const {return x*p.x+y*p.y+z*p.z;}
    } groups[directions/4];
    for(int i=0;i<directions;i+=4){
      auto& g=groups[i/4];
      g.x.Set(axis[i].x,axis[i+1].x,axis[i+2].x,axis[i+3].x);
      g.y.Set(axis[i].y,axis[i+1].y,axis[i+2].y,axis[i+3].y);
      g.z.Set(axis[i].z,axis[i+1].z,axis[i+2].z,axis[i+3].z);
    }
    std::vector<plVec3> points;
    for(int bone:{3,2}){
      points.clear();
      for(int i=0;i<vertices;i++){
        if(mesh[i*4+3].y!=bone)continue;
        const auto point=mesh[i*4].GetAsVec3()-head;
        if(bone==2 && point.z<-.18f)continue;
        points.push_back(point);
      }
      if(points.empty())continue;
      std::sort(points.begin(),points.end());
      points.erase(std::unique(points.begin(),points.end()),points.end());
      for(auto& g:groups)g.limit.Set(-1.e6f);
      for(const auto& point:points)for(auto& g:groups)g.limit=g.limit.CompMax(g.Project(point));
      float limit[directions];
      for(int j=0;j<directions;j+=4)groups[j/4].limit.Store<4>(limit+j);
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
            plSimdVec4f best=groups[0].Project(sample)-groups[0].limit;
            plSimdVec4f id(0,1,2,3),winner=id;
            for(int m=1;m<directions/4;m++){
              const auto& g=groups[m];
              const auto distance=g.Project(sample)-g.limit;
              id+=plSimdVec4f(4.f);
              winner=plSimdVec4f::Select(distance>best,id,winner);
              best=best.CompMax(distance);
            }
            const plSimdVec4f peak(best.HorizontalMax<4>());
            const auto tied=plSimdVec4f::Select(best==peak,winner,plSimdVec4f(float(directions)));
            j=int(float(tied.HorizontalMin<4>()));
            if(j==directions)j=0;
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
  int neighbours[64]={};
  // The fractional strand index runs across a lock. Fit its two edges to nearby paths on the same layer.
  void FitNeighbours(const plVec4* segments,int size,plVec3 head){
    plVec3 across[64];
    std::fill_n(across,64,plVec3::MakeZero());
    for(int j=0;j<size;j+=32){
      const auto* s=segments+j*4;
      const float phase=-1.f-s[2].w;
      const int i=Lock(s[2].w);
      across[i]+=(s[64].GetAsVec3()-head-locks[i][4].rest)*(phase-floorf(phase)-.5f);
    }
    std::fill_n(neighbours,64,0);
    for(int i=2;i<64;i++){
      if(!count[i] || !freedom[i] || locks[i][8].rest.y>=0 || across[i].GetLengthSquared()<1.e-8f)continue;
      const auto axis=across[i].GetNormalized();
      float best[2]={.0064f,.0064f};
      int edge[2]={i,i};
      for(int j=2;j<64;j++){
        if(j==i || !count[j] || !freedom[j] || locks[j][8].rest.y>=0)continue;
        const auto diff=locks[j][4].rest-locks[i][4].rest;
        const float projection=diff.Dot(axis);
        if(fabsf(projection)<.008f)continue;
        const int side=projection>0;
        float score=(diff-axis*projection).GetLengthSquared();
        for(int k=3;k<=7;k++)score+=.2f*(locks[j][k].rest-locks[i][k].rest).GetLengthSquared();
        if(score<best[side]){best[side]=score;edge[side]=j;}
      }
      neighbours[i]=edge[0]+64*edge[1];
    }
  }
  int longLocks=0;
  struct Bend {
    float angle=0,rate=0;
    void Follow(float target,float frequency,float h){
      rate+=((target-angle)*frequency-1.15f*rate)*frequency*h;
      angle+=rate*h;
    }
  } stream,guard;
  // Each successive bend receives the previous section's impulse, including the roll at that side of the head.
  struct Wake {
    Bend section[4];
    void Step(float drive,float h){
      for(auto& b:section){
        const float start=b.angle;
        b.Follow(drive,34.f,h);
        drive=(start+b.angle)*.5f;
      }
    }
    float Sample(float t) const {
      const int i=plMath::Min(int(t),2);
      return plMath::Lerp(section[i].angle,section[i+1].angle,t-i);
    }
  } left,right;
  static float StrandReach(const plVec4* motion,int k){
    if(k==0 || motion[k].w<=0.f)return 0.f;
    if(k==8)return motion[k].w;
    const auto curvature=(motion[k-1]+motion[k+1]-motion[k]*2.f).GetAsVec3();
    return motion[k].w+curvature.GetLength()*plMath::Min(motion[k].w*24.f,1.f/6.f);
  }
  float flow=0,inflow=0,wave=0,clearanceAngle=0;
  plVec3 origin=plVec3::MakeZero();
  static float Blend(float x){
    x=plMath::Clamp(x,0.f,1.f);
    return x*x*(3-2*x);
  }
  // Airflow lifts the lengths. The head's vertical motion sends a delayed wave down to the ends.
  void Airflow(const Frame& now,const Frame& torso,plVec3 pos,float dt,bool reset){
    if(reset){
      left=right={};stream=guard={};flow=inflow=wave=clearanceAngle=0;
      for(auto& g:guides){g.live=false;g.liftAngle=g.release=0;}
    }else if(dt>0){
      const auto delta=pos-origin;
      const float forward=(delta.x*now.axis[0].y+delta.y*now.axis[1].y)/dt;
      const float lateral=fabsf(delta.x*now.axis[0].x+delta.y*now.axis[1].x)/dt;
      const float bob=plMath::Clamp((now.center.z-previous.center.z-delta.z)/dt,-1.f,1.f);
      const float roll=plMath::Clamp(.15f*(now.axis[2].x-previous.axis[2].x)/dt,-.40f,.40f);
      const float speed=plMath::Sqrt(delta.x*delta.x+delta.y*delta.y)/dt;
      const float target=Blend(speed/8.f);
      flow+=(target-flow)*(1.f-expf(-dt*(target>flow?13.f:6.5f)));
      if(flow<.0001f)flow=0;
      wave=fmodf(wave+dt*(4.f+.81f*plMath::Min(10.f,speed)),6.28318531f);
      const float wind=Blend(forward/7.f);
      // A deep forward fold or a sidestep swings the hem into the resting lengths.
      const float folded=Blend((-torso.axis[2].y-.36f)/.30f);
      const float safety=plMath::Max(.80f*folded,plMath::Min(.38f,lateral*.10f));
      const int steps=plMath::Max(1,int(plMath::Ceil(dt*120.f-.0001f)));
      // Build up the stride response after push-off so the initial head dip cannot flip the ends over the crown.
      const float gain=1.f-expf(-4.5f*dt/steps);
      for(int k=0;k<steps;k++){
        inflow+=(wind-inflow)*gain;
        stream.Follow(wind,19.f,dt/steps);
        guard.Follow(safety,21.f,dt/steps);
        left.Step((roll-bob)*wind*inflow,dt/steps);
        right.Step((-roll-bob)*wind*inflow,dt/steps);
      }
      clearanceAngle=plMath::Max(safety,guard.angle);
      guard.angle=clearanceAngle;
    }
    origin=pos;
  }
  struct Guide {
    plVec3 point[9],speed[9],target[9],trail[9],velocity[9];
    float liftAngle=0,release=0;
    bool live=false;
  } guides[64];

  // Dynamic Follow-the-Leader. Project from the root, then return part of each correction to the parent velocity.
  static void Follow(Guide& g,const Particle* chain,const plVec3* target,float dt){
    if(!g.live){
      std::copy_n(target,9,g.point);
      std::fill_n(g.speed,9,plVec3::MakeZero());
      g.live=true;
    }else if(dt>0){
      const int steps=plMath::Max(1,int(plMath::Ceil(dt*120.f-.0001f)));
      const float h=dt/steps;
      plVec3 next[9],delta[10];
      delta[9].SetZero();
      for(int step=1;step<=steps;step++){
        const float t=float(step)/steps;
        auto goal=plMath::Lerp(g.target[0],target[0],t);
        next[0]=goal;
        for(int k=1;k<=8;k++){
          const auto aim=plMath::Lerp(g.target[k],target[k],t);
          const float stiffness=chain[k].stiffness;
          const auto bend=(aim-goal)-(g.point[k]-g.point[k-1]);
          const auto force=(aim-g.point[k])*(stiffness*stiffness)+bend*980.f;
          const auto prediction=g.point[k]+(g.speed[k]*(1.f-1.54f*stiffness*h)+force*h)*h;
          auto dir=prediction-next[k-1];
          if(dir.GetLengthSquared()<1.e-10f)dir=aim-goal;
          next[k]=next[k-1]+dir*(chain[k].span/plMath::Max(1.e-6f,dir.GetLength()));
          delta[k]=next[k]-prediction;
          goal=aim;
        }
        for(int k=1;k<=8;k++)g.speed[k]=(next[k]-g.point[k]-.55f*delta[k+1])/h;
        std::copy_n(next,9,g.point);
      }
    }
    std::copy_n(target,9,g.target);
  }
  // A moving rest curve shapes the gust. Retain the combed crown and gradually loosen the curled tips.
  void Sweep(const Frame& now,const Frame& torso,const Particle* chain,plVec4* motion,float dt,int index,float sweep){
    const float side=plMath::Clamp(chain[5].rest.x/.055f,-1.f,1.f);
    const float layer=plMath::Clamp((-chain[5].rest.y-.112f)*28.f,-1.f,1.f);
    const float shortLift=.12f*Blend((chain[8].rest.z+.36f)/.16f);
    const float crown=Blend((chain[0].rest.z-.095f)/.09f);
    const float shoulder=Blend((chain[5].rest.y+.084f)/.018f);
    const float pitch=1.03f+.17f*layer+.018f*crown+.21f*shoulder+shortLift+.036f*sinf(index*2.4f);
    const auto center=now.center-origin;
    auto& g=guides[index];
    // On braking, outer layers retain their sweep longer than sheltered locks.
    const float wind=plMath::Clamp(stream.angle,0.f,1.f);
    if(dt>0 && (g.release>0 || wind>0)){
      const float decay=expf(-dt*(14.f-5.f*layer));
      g.release=plMath::Max(wind,wind+(g.release-wind)*decay);
      if(g.release<.001f)g.release=0;
    }
    plVec3 target[9];
    target[0]=center+now.Rotate(chain[0].rest);
    auto last=torso.Local(now.Rotate(chain[0].rest));
    auto offset=plVec3::MakeZero();
    if(g.release>0)for(int k=1;k<=8;k++){
      const auto rest=chain[k].rest;
      const float depth=-.5f*(chain[k-1].rest.z+rest.z);
      const float phase=Blend((depth+.15f)/.58f);
      const float lag=plMath::Clamp((depth+.012f)*(3.3f-2.05f*layer)+.80f*Blend((depth-.26f)/.18f),0.f,3.f);
      const float pulse=plMath::Lerp(left.Sample(lag),right.Sample(lag),.5f+.5f*side);
      const float opening=.12f+.88f*Blend((depth+.20f)/.36f);
      const float air=plMath::Lerp(wind,g.release,Blend((depth-.14f)/.24f));
      const float curve=air*(pitch-.34f*phase*phase)+(.47f+.34f*phase)*pulse;
      const auto link=rest-chain[k-1].rest;
      // A lock already swept behind the ear needs less rotation than a vertical lock.
      const float span=chain[k].span;
      const float swept=plMath::Max(0.f,-link.y)/plMath::Max(.001f,span);
      const float angle=opening*(curve-.5f*wind*swept*Blend((.28f-depth)/.18f));
      const float s=sinf(angle),c=cosf(angle);
      const float back=link.y*c+link.z*s;
      const float fan=wind*phase*(.22f*side+.18f*cosf(wave+side*1.12f+layer*1.4f-2.65f*phase));
      const float u=sinf(fan),v=cosf(fan);
      auto tangent=plVec3(link.x*v-back*u,link.x*u+back*v,link.z*c-link.y*s);
      const float comb=wind*Blend((depth-.12f)/.26f);
      tangent=plMath::Lerp(tangent,plVec3(u*s,-v*s,-c)*span,.85f*comb);
      target[k]=target[k-1]+now.Rotate(tangent);
    }
    // The exposed crown lifts off the scalp as the head drops. Let the crest pass behind the ears.
    if(g.release>0 && crown>0 && wind>0)for(int k=1;k<=5;k++){
      const float lift=Blend(k*.5f)*(1.f-Blend((k-2.f)/4.f));
      const float t=(k-1)*.38f;
      const float bob=plMath::Lerp(left.Sample(t),right.Sample(t),.5f+.5f*side);
      const float rise=crown*wind*lift*(.009f+.010f*plMath::Clamp(bob,-1.f,1.f));
      target[k]+=now.Rotate(plVec3(.35f*side,-.70f,.88f)*rise);
    }
    // The rising arm deflects the lengths before sleeve contact. Feed this to the guide so the tips follow later.
    if(g.release>0 && sweep!=0)for(int k=1;k<=8;k++){
      const auto p=now.Local(target[k]-center);
      const float arc=Blend((-p.y-.025f)/.160f)*Blend((.13f-chain[k].rest.z)/.16f)*(1.f-.38f*Blend((-.325f-p.y)/.27f));
      const float rim=Blend((fabsf(p.x)-.008f)/.145f);
      target[k]+=now.Rotate(plVec3(-sweep*arc*(.023f+.081f*rim),-.024f*arc*rim*fabsf(sweep),0.f));
    }
    if(wind<1 && clearanceAngle>0)for(int k=1;k<=8;k++){
      const auto rest=chain[k].rest;
      const float depth=-.5f*(chain[k-1].rest.z+rest.z);
      // During a vault the hem swings forward. Retain chest-relative clearance until the locks lift off.
      const auto p=torso.Local(now.Rotate(rest+motion[k].GetAsVec3()));
      const float a=clearanceAngle*Blend((depth-.005f)/.17f)*Blend((-chain[8].rest.z-.16f)/.24f);
      const auto d=p-last;
      offset+=plVec3(0,d.y*(cosf(a)-1.f)+d.z*sinf(a),d.z*(cosf(a)-1.f)-d.y*sinf(a));
      motion[k]+=now.Local(torso.Rotate(offset)).GetAsVec4(0);
      last=p;
    }
    if(g.release>0){
      const bool first=!g.live;
      Follow(g,chain,target,dt);
      for(int k=1;k<=8;k++){
        const auto rest=chain[k].rest;
        const float length=Blend((.08f-rest.z)/.48f);
        const float limit=.005f+.165f*length;
        auto drift=g.point[k]-target[k];
        drift*=limit/plMath::Sqrt(limit*limit+drift.GetLengthSquared());
        // Let the outer lengths trail sudden changes of heading and the impact of each footfall.
        const auto destination=target[k]+drift;
        if(first){
          g.trail[k]=destination;
          g.velocity[k].SetZero();
        }else if(dt>0){
          // Exact damped oscillator. Keep the stride response while rejecting single-frame changes in direction.
          const float omega=38.f-(10.f-4.25f*layer)*length;
          constexpr float damping=.74f;
          const float drag=damping*omega,frequency=plMath::Sqrt(1.f-damping*damping)*omega;
          const float decay=expf(-drag*dt);
          const float s=sinf(frequency*dt)*decay/frequency,c=cosf(frequency*dt)*decay;
          const auto error=g.trail[k]-destination;
          g.trail[k]=destination+error*(c+drag*s)+g.velocity[k]*s;
          g.velocity[k]=g.velocity[k]*(c-drag*s)-error*(omega*omega*s);
        }
        auto swing=now.Local(plMath::Lerp(destination,g.trail[k],Blend((.10f-rest.z)/.33f))-center)-rest;
        // Return to the fitted neck before the loose ends settle.
        const float gap=.042f+.030f*Blend((-rest.y-.042f)/.04f);
        const float limitY=-gap*Blend((.135f-rest.z)/.27f);
        const float soften=plMath::Max(0.f,1.f-fabsf(swing.y-limitY)/.018f);
        swing.y=plMath::Min(swing.y,limitY)-.0045f*soften*soften;
        const float weight=plMath::Lerp(wind,g.release,Blend((-.16f-rest.z)/.24f));
        motion[k]=plMath::Lerp(motion[k].GetAsVec3(),swing,weight).GetAsVec4(0);
      }
    }else g.live=false;
    for(int k=1;k<=8;k++){
      const auto p=chain[k].rest;
      const float temple=Blend((fabsf(p.x)-.028f)/.05f)*Blend((p.z+.07f)/.12f);
      motion[k].x+=side*.017f*temple*flow;
    }
    // Spread waist clearance over the arc. A local push on one short link can flip a tip on contact.
    float angle=0,contact=0;
    const float proximity=Blend(flow*2.8f+clearanceAngle*2.f);
    for(int k=1;k<=8;k++){
      const auto p=torso.Local(now.Rotate(chain[k].rest+motion[k].GetAsVec3()));
      if(p.z>-.20f)continue;
      const float lower=Blend((-.22f-p.z)/.21f);
      const float gap=(.09f+.119f*lower)*proximity*(1.f-.20f*Blend((fabsf(p.x)-.10f)/.1f));
      const float need=(p.y+gap)/(-p.z);
      const float band=(.16f+.13f*wind)*proximity;
      const float lead=plMath::Clamp(need+band,0.f,2.f*band);
      const float turn=need>=band?need:lead*lead/plMath::Max(4.f*band,1.e-6f);
      const float influence=Blend((-.20f-p.z)/.14f);
      angle=plMath::Max(angle,turn*influence);
      contact=plMath::Max(contact,(need-.11f*wind)*influence);
    }
    auto& liftAngle=g.liftAngle;
    // Ease into the waist clearance band. Only the inner contact surface requires immediate correction.
    if(dt>0){
      const float response=angle>liftAngle?22.f:15.f;
      liftAngle+=(angle-liftAngle)*(1.f-expf(-response*dt));
      liftAngle=plMath::Min(.64f,plMath::Max(contact,liftAngle));
      if(liftAngle<.00001f)liftAngle=0;
    }
    if(liftAngle>0)for(int k=1;k<=8;k++){
      const auto p=torso.Local(now.Rotate(chain[k].rest+motion[k].GetAsVec3()));
      const float a=liftAngle*Blend((-.045f-p.z)/.22f);
      const auto shift=plVec3(0,p.y*(cosf(a)-1.f)+p.z*sinf(a),p.z*(cosf(a)-1.f)-p.y*sinf(a));
      motion[k]+=now.Local(torso.Rotate(shift)).GetAsVec4(0);
    }
  }
  struct Sleeve {
    plVec3 start,dir;
    float lengthSquared;
    void Set(plVec3 a,plVec3 b){
      start=a;dir=b-a;
      lengthSquared=plMath::Max(.0001f,dir.GetLengthSquared());
    }
    plVec3 ClosestDelta(plVec3 offset) const {
      return offset-dir*plMath::Clamp(offset.Dot(dir)/lengthSquared,0.f,1.f);
    }
  };
  // Reuse each arm's two capsules for all guide knots and midpoints.
  static float SleeveLift(plVec3 p,plVec3 axis,const Sleeve* arm,float margin,float padding){
    float amount=0;
    for(int bone=0;bone<2;bone++){
      const auto start=p-arm[bone].start;
      const auto closest=arm[bone].ClosestDelta(start);
      // Vela's sleeve radii plus the thickness of the moving bundle.
      const float radius=(bone==0?.061f:.045f)+.025f+padding;
      if(closest.GetLengthSquared()>(radius+margin)*(radius+margin))continue;
      // Approach the tangent continuously, even when the hair starts behind the capsule centre.
      const float weight=margin>0?Blend((radius+margin-closest.GetLength())/margin):1.f;
      const float startAmount=amount;
      for(int pass=0;pass<4;pass++){
        const auto d=arm[bone].ClosestDelta(start+axis*amount);
        const float dot=d.Dot(axis);
        const float pad=radius+margin*.45f;
        const float move=plMath::Sqrt(plMath::Max(0.f,pad*pad-d.GetLengthSquared()+dot*dot))-dot;
        if(move<.0001f)break;
        amount=plMath::Min(.135f,amount+move);
      }
      amount=plMath::Lerp(startAmount,amount,weight);
    }
    return amount;
  }
  // Keep the roots head-bound and carry the lengths in chest space below the collar.
  void Drape(const Frame& now,const plVec4* rows,plVec4* output,const plVec4* joints,bool reset,float dt,bool external){
    extent=.036f;
    if(!longLocks)return;
    const Frame torso{now.center,{rows[6].GetAsVec3(),rows[7].GetAsVec3(),rows[8].GetAsVec3()}};
    if(!external){
      Airflow(now,torso,rows[48].GetAsVec3(),dt,reset);
      // The fixed root of guide 1 stores the shared phase. Plasma's weights stay within [-1,1].
      output[9].w=flow>0?wave+2.f:0.f;
    }
    plVec3 arms[6];
    if(joints)for(int n=0;n<6;n++){
      const auto x=joints[n+4].GetAsVec3().GetAsVec4(1);
      const auto r=rows+3*(n+4);
      arms[n]=torso.Local(plVec3(r[0].Dot(x),r[1].Dot(x),r[2].Dot(x))-now.center);
    }
    Sleeve sleeves[4];
    if(joints)for(int side=0;side<2;side++)for(int bone=0;bone<2;bone++){
      const int joint=side*3+bone;
      sleeves[side*2+bone].Set(arms[joint],arms[joint+1]);
    }
    const float rotation=plMath::Sqrt((now.axis[0]-torso.axis[0]).GetLengthSquared()+
      (now.axis[1]-torso.axis[1]).GetLengthSquared());
    const float clearance=plMath::Clamp((rotation-.1f)*.015f,0.f,.012f);
    auto reach=[&](int n){return joints?Blend((.12f-now.Local(torso.Rotate(arms[n])).y)/.25f):0.f;};
    const float rightArm=reach(1),leftArm=-reach(4);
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
      const bool rear=!external && chain[8].rest.y<0 && freedom[i]>0;
      if(rear && (clearanceAngle>0 || flow>0 || guides[i].live || guides[i].liftAngle>0))
        Sweep(now,torso,chain,motion,dt,i,chain[5].rest.x>0?rightArm:leftArm);
      if(joints){
        const float front=chain[8].rest.y>0?1.f:-1.f;
        const float side=chain[5].rest.x>0?1.f:-1.f;
        const auto sleeve=arms+(side>0?0:3);
        // Slide across a raised sleeve. Ease toward forward as the elbow moves across the chest.
        const float breadth=plMath::Max(.04f,sleeve[0].x*side);
        const float tuck=Blend((sleeve[1].x*side/breadth-.2f)/.6f);
        // Slide inward when the elbow sweeps behind the shoulder.
        const float close=Blend((.205f-sleeve[1].x*side)/.075f)*Blend(-sleeve[1].y/.18f);
        const auto axis=plVec3((front>0?-2.45f*tuck:-.42f-1.55f*close)*side,front,0).GetNormalized();
        const auto* capsules=sleeves+(side>0?0:2);
        const float padding=.012f*Blend((fabsf(axis.x)-.6f)/.28f);
        float push[9]={},outer[9]={};
        const float margin=rear?.016f*flow:0.f;
        auto lastPoint=torso.Local(now.Rotate(chain[0].rest));
        for(int k=1;k<=8;k++){
          const auto p=torso.Local(now.Rotate(chain[k].rest+motion[k].GetAsVec3()));
          outer[k]=rear?Blend((p.x*side-.12f)/.034f)*Blend((-p.y-.04f)/.05f):0.f;
          const float gap=-.02f+.065f*outer[k]-p.z;
          if(gap>=-margin){
            const float blend=margin>0?Blend(1.f+gap/margin):1.f;
            push[k]=SleeveLift(p,axis,capsules,margin,padding)*blend;
            // Long guides can cross a moving sleeve between two clear knots.
            const float between=SleeveLift((p+lastPoint)*.5f,axis,capsules,margin,padding)*blend;
            push[k]=plMath::Max(push[k],between);
            push[k-1]=plMath::Max(push[k-1],between);
          }
          lastPoint=p;
        }
        // Follow a closing arm immediately, then ease the bundle back onto the shoulder.
        for(int k=1;k<=8;k++){
          float m=0;
          for(int j=1;j<=8;j++)m=plMath::Max(m,push[j]*plMath::Max(0.f,1-.42f*float(abs(k-j))));
          m*=Blend((.03f+.068f*outer[k]-chain[k].rest.z)/.117f);
          auto& prior=lift[i][k];
          prior=reset?m:plMath::Max(m,prior-1.1f*dt);
          if(prior>0)motion[k]+=now.Local(torso.Rotate(axis*prior)).GetAsVec4(0);
        }
      }
      // Guide 0 reserves its first three weights for the renderer.
      if(rear && flow>0){
        if(i>=2)motion[0].w=float(neighbours[i]);
        for(int k=i?1:3;k<=8;k++){
          const auto p=torso.Local(now.Rotate(chain[k].rest+motion[k].GetAsVec3()));
          const float upper=Blend((chain[k].rest.z+.08f)/.18f)*Blend((-chain[k].rest.y-.012f)/.06f);
          const float clear=Blend((-p.y-.095f)/.18f);
          const float space=plMath::Max(upper,clear*plMath::Max(Blend((-.18f-p.y)/.15f),1.f-Blend(lift[i][k]/.026f)));
          const float reach=Blend(k*.125f);
          motion[k].w=.126f*flow*space*reach;
        }
      }
      for(int k=1;k<=8;k++)extent=plMath::Max(extent,motion[k].GetAsVec3().GetLength()+
        (external?.036f:StrandReach(motion,k)));
    }
  }
  float last=-1.f;
  int count[64]={};
  Particle locks[64][9];
  bool ready=false;
public:
  static constexpr int Nodes=64*9;
  float Extent() const {return extent;}
  // Bound each swept bundle around the original depth centre, including the full free-strand envelope.
  float Radius(plVec3 center,const plVec4* offsets) const {
    float radius=0;
    for(int i=0;i<64;i++)if(count[i])for(int k=0;k<=8;k++){
      const auto& p=locks[i][k];
      const auto d=offsets[9*i+k];
      const float reach=(p.rest+d.GetAsVec3()-center).GetLength()+p.radius;
      radius=plMath::Max(radius,reach+StrandReach(offsets+9*i,k));
    }
    return radius+.004f;
  }
  float SwingPeak() const {return swingPeak;}
  float LongTipMeanSquare() const {
    float sum=0;
    for(int i=0;i<64;i++)if(count[i] && locks[i][8].rest.z<=-.16f)sum+=locks[i][8].offset.GetLengthSquared();
    return longLocks?sum/longLocks:0.f;
  }
  int LongLocks() const {return longLocks;}
  bool HasGuide(int i) const {return ready && count[i]>0;}
  int GuideStrands(int i) const {return count[i];}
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
      for(auto& p:locks[i]){p.rest.SetZero();p.radius=0;p.stops.clear();p.Reset();}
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
      const float response=plMath::Clamp(26.f-60.f*(locks[i][5].rest.y+.1f),22.f,32.f);
      float length=0;
      for(int k=1;k<=8;k++){
        auto& p=locks[i][k];
        p.span=(p.rest-locks[i][k-1].rest).GetLength();
        p.stiffness=response+23.f*Blend((p.rest.z+.16f)/.28f);
        length+=p.span;
      }
      freedom[i]=0;
      if(tip.z<=-.16f){
        longLocks++;
        // Allow more swing as the ends clear the shoulders. Front curls rest on the chest.
        const float drop=tip.y>0?.08f:Blend((-tip.z-.16f)/.18f);
        freedom[i]=Blend((length-.30f)/.38f)*drop;
      }
    }
    // Assign chord error to both surrounding knots. Interpolation then encloses every segment endpoint.
    for(int i=0;i<size;i+=32){
      const auto* s=segments+i*4;
      auto* chain=locks[Lock(s[2].w)];
      for(int j=0;j<=32;j++){
        const int k=plMath::Min(j/4,7);
        auto& a=chain[k];auto& b=chain[k+1];
        const auto p=s[j?4*j-3:0].GetAsVec3()-head;
        const float r=(p-plMath::Lerp(a.rest,b.rest,(j-4*k)*.25f)).GetLength();
        a.radius=plMath::Max(a.radius,r);b.radius=plMath::Max(b.radius,r);
      }
    }
    Fit(mesh,vertices,segments,size,head);
    FitLayers(size);
    FitNeighbours(segments,size,head);
    return ready=true;
  }
  void Invalidate(){last=-1.f;}

  bool Step(const plVec4* rows,plVec3 center,plVec4* output,const plVec4* joints=nullptr,bool external=false,bool studio=false){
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
      const float release=studio && i>=15 && i!=16 && i!=17 && i!=40
        ?Blend((-chain[8].rest.z-.045f)/.19f):0.f;
      const float frequency=plMath::Lerp((25.f+variation*.62f)/plMath::Sqrt(softness),11.5f+variation*.48f,flex)*(1-.32f*release);
      const float damping=(1.08f-.12f*flex-.14f*release)*frequency;
      const float travel=plMath::Lerp(.036f*softness,.108f,flex)+.023f*release;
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
          drive[k]=(inertia*(.52f+.24f*flex)-speed*(2.35f+.65f*flex)+tilt)*(weight*(1+.35f*release));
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
            if(span>.0001f)x+=link*((p.span/span-1.f)*.75f);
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
