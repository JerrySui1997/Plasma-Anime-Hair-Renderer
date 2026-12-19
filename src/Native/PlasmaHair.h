#pragma once
#include "PlayerHair.h"
#include <RendererCore/Hair/HairComponent.h>
#include <RendererCore/RenderWorld/RenderWorld.h>
#include <RendererFoundation/Device/Device.h>
#include <RendererFoundation/Resources/ReadbackHelper.h>
#include <Foundation/Utilities/CommandLineUtils.h>
#include <atomic>

// A nine-point proxy strand per lock keeps interpolation in Plasma without duplicating the full groom.
class PlasmaHair {
  static constexpr int Guides=64, Points=9;
  static_assert(Guides*Points==PlayerHair::Nodes);
  plHairStrandResourceHandle groom;
  plGALBufferHandle rest,points[2],limits,output;
  plShaderResourceHandle convert;
  plMat4 lastStep=plMat4::MakeIdentity();
  plVec3 origin=plVec3::MakeZero();
  plUInt64 previousFrame=0;
  float last=-1,accumulator=0;
  plUInt64 key=0;
  bool reported=false;
  plGALReadbackBufferHelper readback;
  plEventSubscriptionID audit=0;
  mutable bool submitted=false;
  int samples=0,invalid=0,moving=0,posed=0;
  int replayFrame=0;
  float peak=0,root=0,penetration=0,fit=0;
  void Audit(const PlayerHair& hair){
    if(readback.GetCurrentFence()){
      if(readback.GetReadbackResult(plTime::MakeZero())!=plGALAsyncResult::Ready)return;
      plArrayPtr<const plUInt8> bytes;
      const auto lock=readback.LockBuffer(bytes);
      if(!lock || bytes.GetCount()!=(52+2*PlayerHair::Nodes)*16){invalid++;return;}
      const auto* pose=reinterpret_cast<const plVec4*>(bytes.GetPtr());
      if(pose[48].w!=1 || pose[52].w<1 || pose[53].w<pose[52].w)invalid++;
      float distance=0,carried=0;
      for(int n=0;n<PlayerHair::Nodes;n++){
        const auto finalPoint=pose[52+n].GetAsVec3();
        const auto base=pose[52+PlayerHair::Nodes+n].GetAsVec3();
        const auto v=finalPoint-base;
        if(!v.IsValid() || (!hair.HasGuide(n/9) && (!finalPoint.IsZero() || !base.IsZero()))){invalid++;continue;}
        if(n%9==0)root=plMath::Max(root,finalPoint.GetLength());
        carried=plMath::Max(carried,base.GetLength());
        distance=plMath::Max(distance,v.GetLength());
        for(const auto& plane:hair.GuideStops(n))
          penetration=plMath::Max(penetration,-plane.w-plane.GetAsVec3().Dot(v));
      }
      if(carried>.0005f)posed++;
      fit=plMath::Max(fit,carried);
      if(distance>.0005f)moving++;
      peak=plMath::Max(peak,distance);
      samples++;
    }
    if(!submitted){readback.Reset();return;}
    submitted=false;
    auto* device=plGALDevice::GetDefaultDevice();
    auto* encoder=device->BeginCommands("Sunny / Audit guide offsets");
    readback.ReadbackBuffer(*encoder,output);
    device->EndCommands(encoder);
  }
  static plHairGuideFrameData Frame(const plMat4& m){
    plHairGuideFrameData f;
    f.Row0=m.GetRow(0);f.Row1=m.GetRow(1);f.Row2=m.GetRow(2);
    return f;
  }
public:
  bool Active() const {return !output.IsInvalidated();}
  plGALBufferHandle Pose() const {return output;}
  bool Build(const PlayerHair& hair){
    if(plHairSimulationBackend::ResolveMode(plHairSimulationMode::StandardCompute)!=plHairSimulationMode::StandardCompute)
      return false;
    plHairGroomDescriptor d;
    d.m_uiPointsPerStrand=d.m_uiPointsPerGuide=Points;
    auto& group=d.m_Groups.ExpandAndGetRef();
    group.m_sName="Sunny locks";
    group.m_Simulation.m_fGravityScale=.12f;
    group.m_Simulation.m_fDamping=.23f;
    group.m_Simulation.m_fInertia=.48f;
    group.m_Simulation.m_fRootStiffness=.6f;
    group.m_Simulation.m_fTipStiffness=.085f;
    std::vector<plVec4> planes(PlayerHair::Nodes,plVec4(0,0,0,0));
    for(int i=0;i<Guides;i++){
      if(!hair.HasGuide(i))continue;
      const auto index=group.m_uiGuideCount++;
      float length=0;
      for(int j=0;j<Points;j++){
        const int n=i*Points+j;
        const auto p=hair.GuideRest(n);
        if(!p.IsValid())return false;
        if(j)length+=(p-hair.GuideRest(n-1)).GetLength();
        d.m_GuidePoints.PushBack(p);
        const auto& stops=hair.GuideStops(n);
        planes[n]=plVec4(float(planes.size()),float(stops.size()),float(index*Points+j),1);
        planes.insert(planes.end(),stops.begin(),stops.end());
      }
      if(length<.0001f)return false;
      group.m_fMaxStrandLength=plMath::Max(length,group.m_fMaxStrandLength);
      d.m_StrandLengths.PushBack(length);
      d.m_StrandRootWidths.PushBack(.000075f);
      d.m_StrandTipWidths.PushBack(.000015f);
      d.m_StrandRootUVs.PushBack(plVec2::MakeZero());
      d.m_StrandSkyFibres.PushBack(plVec2::MakeZero());
      d.m_StrandRandoms.PushBack(float(i)/Guides);
      plHairGuideBinding binding;
      for(auto& slot:binding.m_uiGuides)slot=index;
      d.m_StrandGuides.PushBack(binding);
    }
    if(!group.m_uiGuideCount)return false;
    group.m_uiStrandCount=group.m_uiGuideCount;
    d.m_StrandPoints=d.m_GuidePoints;
    d.m_Bounds=plBoundingBoxSphere::MakeFromPoints(d.m_StrandPoints.GetData(),d.m_StrandPoints.GetCount());
    plStringBuilder reason;
    if(d.Validate(&reason).Failed()){plLog::Warning("Sunny | Invalid lock groom {}",reason);return false;}
    static std::atomic<plUInt32> serial{0};
    key=0x53554e5900000000ull | ++serial;
    plStringBuilder id;
    id.SetFormat("SunnyLocks-{}",key);
    groom=plResourceManager::CreateResource<plHairStrandResource>(id,std::move(d));
    plResourceLock<plHairStrandResource> res(groom,plResourceAcquireMode::BlockTillLoaded);
    rest=res->GetStrandPointBuffer();
    if(rest.IsInvalidated() || res->GetGuidePointBuffer().IsInvalidated() ||
       res->GetStrandDataBuffer().IsInvalidated() || res->GetGuideDataBuffer().IsInvalidated() ||
       res->GetGuideBindingBuffer().IsInvalidated()){Close();return false;}
    auto* device=plGALDevice::GetDefaultDevice();
    plGALBufferCreationDescription desc;
    desc.m_uiStructSize=16;desc.m_uiTotalSize=plUInt32(planes.size())*16;
    desc.m_BufferFlags=plGALBufferUsageFlags::StructuredBuffer|plGALBufferUsageFlags::ShaderResource;
    desc.m_ResourceAccess.m_bImmutable=true;
    limits=device->CreateBuffer(desc,plMakeArrayPtr(planes.data(),plUInt32(planes.size())).ToByteArray());
    desc.m_uiTotalSize=(52+2*PlayerHair::Nodes)*16;
    desc.m_BufferFlags|=plGALBufferUsageFlags::UnorderedAccess;
    desc.m_ResourceAccess.m_bImmutable=false;
    output=device->CreateBuffer(desc);
    if(limits.IsInvalidated() || !Active()){Close();return false;}
    convert=plResourceManager::LoadResource<plShaderResource>("Shaders/ThreadGuides.plShader");
    wchar_t flag[2]={};
    if(!plCommandLineUtils::GetGlobalInstance()->GetStringOption("-sunnyCapture").IsEmpty() &&
       GetEnvironmentVariableW(L"SUNNY_HAIR_AUDIT",flag,2)==1 && flag[0]=='1'){
      audit=plRenderWorld::GetRenderEvent().AddEventHandler([this,&hair](const plRenderWorldRenderEvent& event){
        if(event.m_Type==plRenderWorldRenderEvent::Type::EndRender)Audit(hair);
      });
    }
    plLog::Info("Sunny | Plasma Standard Compute, {} guides, {} contact planes",res->GetGuideCount(),planes.size()-PlayerHair::Nodes);
    return true;
  }
  void Queue(plWorld& world,const plVec4* rows,plVec3 center){
    plResourceLock<plHairStrandResource> res(groom,plResourceAcquireMode::BlockTillLoaded);
    plHairInstanceFrame frame;
    auto& sim=frame.m_Simulation;
    plMat4 now=plMat4::MakeIdentity();
    for(int k=0;k<3;k++)now.SetRow(k,rows[9+k]);
    float time=rows[48].w;
    if(audit){
      // Only the audit moves the guide frame. The standard capture cameras mostly hold the hero still.
      const int tick=replayFrame++%120;
      time=float(replayFrame)/60.f;
      center.y+=.10f*plMath::Clamp(float(tick-12),0.f,42.f);
    }
    // Keep sub-millimetre displacement precision even when the player is kilometres from world zero.
    now.SetTranslationVector(center-origin);
    const float dt=time-last;
    const auto tick=plRenderWorld::GetFrameCounter();
    sim.m_bReset=last<0 || dt<0 || dt>.125f || tick>previousFrame+1 ||
      (lastStep.GetTranslationVector()-now.GetTranslationVector()).GetLengthSquared()>.95f ||
      now.GetRow(0).GetAsVec3().Dot(lastStep.GetRow(0).GetAsVec3())<-.5f;
    previousFrame=tick;last=time;
    if(sim.m_bReset){
      origin=center;
      now.SetTranslationVector(plVec3::MakeZero());
      lastStep=now;accumulator=0;
    }
    sim.m_fFrameTime=sim.m_bReset?0.f:dt;
    sim.m_uiSteps=plHairComponent::ComputeSimulationSteps(sim.m_fFrameTime,sim.m_fTimeStep,accumulator,&sim.m_fFrameShare);
    plHairGuideFrameData shared[HAIR_GUIDE_FRAME_COUNT];
    shared[HAIR_GUIDE_FRAME_NOW]=Frame(now);
    shared[HAIR_GUIDE_FRAME_LAST_STEP]=Frame(lastStep);
    for(int k=0;k<16;k++)
      lastStep.m_fElementsCM[k]=plMath::Lerp(lastStep.m_fElementsCM[k],now.m_fElementsCM[k],sim.m_fFrameShare);
    shared[HAIR_GUIDE_FRAME_CARRY]=Frame(sim.m_fFrameShare==1.f?plMat4::MakeIdentity():now*lastStep.GetInverse());
    const auto count=res->GetGuideCount();
    for(plUInt32 i=0;i<count;i++)frame.m_GuideFrames.PushBackRange(plMakeArrayPtr(shared));
    sim.m_uiInstanceKey=key;
    sim.m_uiWorldIndex=world.GetIndex();
    sim.m_pWorld=&world;
    sim.m_GuideToWorld=plMakeArrayPtr(&now,1);
    sim.m_uiGuideCount=count;sim.m_uiPointsPerGuide=Points;
    sim.m_hGuideRestPoints=res->GetGuidePointBuffer();
    sim.m_hGuideData=res->GetGuideDataBuffer();
    sim.m_GuideRestPoints=res->GetGuideRestPoints();
    sim.m_GuideGroups=res->GetGuideGroups();
    sim.m_GroupSettings.PushBack(res->GetGroups()[0].m_Simulation);
    frame.m_Mode=plHairSimulationMode::StandardCompute;
    frame.m_hStrandRestPoints=rest;
    frame.m_hStrandData=res->GetStrandDataBuffer();
    frame.m_hGuideBindings=res->GetGuideBindingBuffer();
    frame.m_uiStrandCount=count;frame.m_uiPointsPerStrand=Points;
    frame.m_WorldToObject=now.GetInverse();
    frame.m_GroupStrands.PushBack(plVec2U32(0,count));
    auto& slot=points[plRenderWorld::GetDataIndexForExtraction()];
    slot=plHairInstancePool::UpdateInstance(std::move(frame)).m_hPoints;
    if(!reported && !slot.IsInvalidated()){
      reported=true;
      plLog::Info("Sunny | Plasma guide interpolation ready");
    }
  }
  void Prepare(plRenderGraph& graph,const plGALBufferHandle (&bones)[2]) const {
    auto pass=graph.AddComputePass("Sunny / Bind Plasma guides");
    for(auto b:bones)pass.ReadBuffer(graph.ImportBuffer(b),plGALResourceState::ComputeShaderRead);
    for(auto b:{limits,rest})pass.ReadBuffer(graph.ImportBuffer(b),plGALResourceState::ComputeShaderRead);
    pass.WriteBuffer(graph.ImportBuffer(output));
    pass.SetExecuteCallback([this,&bones](const plRenderGraphContext& ctx){
      auto* rc=ctx.GetUserData<plRenderViewContext>()->m_pRenderContext;
      auto& group=rc->GetBindGroup(PL_GAL_BIND_GROUP_RENDER_PASS);
      const auto i=plRenderWorld::GetDataIndexForRendering();
      // The instance pool transitions its rotating output to compute-read before any view executes.
      group.BindBuffer("LockPoints",points[i].IsInvalidated()?rest:points[i]);
      group.BindBuffer("LockRest",rest);
      group.BindBuffer("LockLimits",limits);
      group.BindBuffer("LockPose",bones[i]);
      group.BindBuffer("ThreadPose",output);
      rc->BindShader(convert);
      submitted=rc->Dispatch(9,1,1).Succeeded();
    });
  }
  void Close(){
    if(audit){
      plRenderWorld::GetRenderEvent().RemoveEventHandler(audit);
      readback.Reset();
      plLog::Info("Sunny | Plasma guide audit samples={} moving={} invalid={} rootUm={} peakUm={} contactUm={}",
        samples,moving,invalid,int(root*1e6f),int(peak*1e6f),int(penetration*1e6f));
      plLog::Info("Sunny | Plasma guide pose samples={} peakUm={}",posed,int(fit*1e6f));
      samples=invalid=moving=posed=replayFrame=0;root=peak=penetration=fit=0;
    }
    submitted=false;
    if(key)plHairInstancePool::ReleaseInstance(key);
    key=0;last=-1;reported=false;
    for(auto& p:points)p.Invalidate();
    rest.Invalidate();groom.Invalidate();convert.Invalidate();
    for(auto* b:{&limits,&output})if(!b->IsInvalidated()){
      plGALDevice::GetDefaultDevice()->DestroyBuffer(*b);b->Invalidate();
    }
  }
};
