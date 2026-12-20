struct ThreadFinish {
    float3 gains, broadTint, strokeTint;
    float roughness, bandWidth, stroke;
    uint preset;
};
ThreadFinish threadFinish(uint shot){
    ThreadFinish f;
    f.gains=float3(.98,.72,.58); // Surface R, transmission TT and pigment-filtered internal TRT.
    f.broadTint=float3(.09,.045,.22);
    f.strokeTint=float3(1.08,.48,2.25);
    f.roughness=f.bandWidth=f.stroke=1.;
    f.preset=shot;
    switch(shot){
    case 8: // Matte violet
        f.gains=float3(.53,.65,.43);
        f.roughness=1.62; f.bandWidth=1.47; f.stroke=.14;
        break;
    case 9: // Lacquered violet
        f.gains=float3(1.36,.72,.66);
        f.roughness=.58; f.bandWidth=.78; f.stroke=1.74;
        f.strokeTint=float3(1.62,1.14,2.12);
        break;
    case 10: // Copper ombre
        f.gains=float3(.92,.91,.72);
        f.roughness=1.12; f.bandWidth=1.09; f.stroke=.70;
        f.broadTint=float3(.20,.087,.030);
        f.strokeTint=float3(1.58,.68,.24);
        break;
    case 11: // Black with teal locks
        f.gains=float3(.94,.80,.68);
        f.roughness=.86; f.stroke=.82;
        f.broadTint=float3(.044,.12,.15);
        f.strokeTint=float3(.26,1.28,1.72);
        break;
    case 12: // Pearl silver
        f.gains=float3(.93,1.03,.58);
        f.roughness=1.30; f.bandWidth=1.27; f.stroke=.58;
        f.broadTint=float3(.15,.20,.27);
        f.strokeTint=float3(.88,1.10,1.47);
        break;
    }
    return f;
}
float3 finishPigment(float3 pigment, uint preset, uint id, float t, float lock){
    if(preset<10u || preset>12u)return pigment;
    // The staged groom has 32 segments per strand. Keep its authored pigment variation.
    float along=(float(id&31u)+t)/32.;
    float grain=.67+1.30*dot(pigment,float3(.30,.57,.13));
    if(preset==10u)
        return saturate(grain*lerp(float3(.27,.113,.073),float3(.81,.435,.198),smoothstep(.20,.91,along)));
    if(preset==11u){
        uint group=(uint)floor(lock);
        bool dyed=group==16u || group==17u || group==50u || group==51u;
        float3 teal=lerp(float3(.14,.37,.42),float3(.18,.75,.70),smoothstep(.12,.75,along));
        return saturate(grain*(dyed?teal:float3(.125,.17,.24)));
    }
    return saturate(grain*lerp(float3(.52,.59,.69),float3(.76,.78,.84),smoothstep(.04,.58,along)));
}
float longitudinal(float a,float width){
    float x=a/width;
    return exp2(-x*x);
}
// Two shifted Kajiya-Kay lobes. Repeated squaring gives sin^32 and sin^8.
float2 strandShine(float a,float shift){
    float2 x=a+float2(shift,-2.*shift);
    float2 k=saturate(1.-x*x);
    k*=k;
    k*=k;
    k.x*=k.x;
    k.x*=k.x;
    return k;
}
// Dual-scattering approximation. Forward transport loses energy more slowly
// than the direct beam. Local return includes successive forward/backward events.
float3 fiberScatter(float3 pigment,float visibility,float cosTheta,float back,float3 incident){
    float3 albedo=clamp(pigment,.03,.94);
    float3 f=.31+.58*albedo;
    float3 b=(1.-f)*albedo*.68;
    float3 through=exp2(log2(max(visibility,.0001))*(1.-f));
    float3 forward=max(through-visibility,0.);
    float3 local=b/max(.15,1.-f*f);
    float3 indirect=forward*(.32+.68*back)+local*(1.-visibility)*(.34+.66*through);
    return incident*albedo*indirect*(.075+.16*cosTheta);
}
struct ThreadLighting {
    float sun;
    float3 bounce,lamps,shop;
    bool sampled;
};
// Use the first visible fibre for the pixel's scene lighting. Keep deep opacity per fibre.
ThreadLighting threadLighting(float3 world,float3 normal,float3 view,float3 base,LightRig sky){
    ThreadLighting scene;
    float3 n=normalize(float3(dot(PlayerRig[9].xyz,normal),dot(PlayerRig[10].xyz,normal),dot(PlayerRig[11].xyz,normal)));
    if(dot(n,view)<0.)n=-n;
    float contact;
    scene.sun=SunAt(world,n,true,sky.sun,contact);
    scene.bounce=ActorBounce(world,n);
    float2 origin=MapOrigin(11);
    scene.lamps=ActorLamps(world,n,view,origin,sky.dusk,FixtureLight(world,n,origin));
    scene.shop=ShopLight(world,n,reflect(-view,n),.32,base)*.42*(1.26+.83*sky.dusk);
    scene.sampled=true;
    return scene;
}
float3 lacquer(Trace s,uint id,float t,float3 p,float3 view,LightRig sky,ThreadFinish finish,
                inout ThreadLighting scene){
    float3 sun=normalize(sky.sun);
    float3 l=headLocalDirection(sun),v=headLocalDirection(view);
    float3 delta=(p-PlayerRig[49].xyz)*1000.;
    float3 n=normalize(lerp(s.n0.xyz,s.n1.xyz,t)+.000001);
    float3 tangent=normalize(s.b.xyz-s.a.xyz+.0000001);
    float3 radial=normalize(float3(delta.x,delta.y-12.,max(-42.,delta.z-60.))+.001);
    bool cut=s.n0.w<0;
    float q=cut?-s.n0.w-1.:atan2(delta.x,delta.y-12.)*10.18592+32.;
    if(q>=128. && q<=192. && cut)q-=128.;
    float lock=cut?q:q*.37;
    float u=frac(lock)*2.-1.,index=floor(lock);
    float area=sin(index*3.89+.82);
    float bang=cut && q<16.?1.:0.;
    float open=1.-smoothstep(75.,175.,delta.z);
    open*=1.-.74*bang;
    float ridge=1.-u*u;
    float sideShade=smoothstep(.58,.98,abs(u));
    float3 across=normalize(cross(tangent,radial)+.0001);
    if(cut && q<64.){
        n=normalize(.43*n+.57*radial+open*(.26*u+.04*sin(3.2*q))*across);
    }
    float3 halfVec=normalize(l+v+.00001);
    float lit=dot(n,l);
    float facing=abs(dot(n,v));
    float3 world=headPoint(p);
    float visibility=hairTransmission(world-headPoint(PlayerRig[49].xyz),sun,9.);
    float occ=1.-visibility;
    float cel=smoothstep(-.21,.12,lit+open*(.055*area-.1*sideShade));
    float warm=cel*(1.-.92*occ);
    float3 pigment=lerp(threadColor((uint)s.a.w),threadColor((uint)s.b.w),t);
    pigment=finishPigment(pigment,finish.preset,id,t,lock);
    float3 base=pow(pigment,2.2);
    if(cut && q>=40.)base*=.83;
    if(!scene.sampled)scene=threadLighting(world,n,view,base,sky);
    float3 direct=sky.key*scene.sun;
    float3 fill=ActorShade(sky.dusk);
    float3 color=base*(fill*(1.+.35*smoothstep(55.,145.,-delta.z))+direct*(.14+.69*warm));
    // Keep reflected light directional through the sweep and darken the exposed roots.
    color*=1.-.36*smoothstep(129.,211.,delta.z);
    color*=1.-.13*bang;
    color*=float3(1.02,.982,1.);
    color*=1.-.14*sideShade*open;
    color*=1.+open*(.05*area+.08*ridge-.12*sideShade)-.29*occ;
    float fiber=sin(q*113.21)*sin(q*79.4);
    // Arc the broad reflection over the back and lift it toward the forehead in profile.
    float bow=lerp(-.00092,.00060,bang)*delta.x*delta.x;
    float along=delta.z-127.+bow+11.*v.z-13.*radial.y*abs(v.x)+9.*l.x*radial.x;
    float band=along-3.2*area-3.*u*area;
    // Stable lock-scale roughness with a smaller continuous fibre-scale perturbation.
    float rough=finish.roughness*clamp(.235+.043*sin(7.31*index+1.7)+.021*area+.014*fiber+.022*sideShade,.15,.34);
    float wide=longitudinal(band,finish.bandWidth*(13.+3.*ridge));
    float flash=(1.-.65*occ)*smoothstep(.04,.34,facing);
    float dark=(1.-.82*bang)*(1.-.72*warm);
    float shift=.065+.036*area;
    float a=dot(tangent,halfVec);
    float2 shine=strandShine(a,shift);
    // Pinch the reflection in the middle and taper the two swept points independently.
    float lane=(u+.13*area)/(.78+.11*area);
    float x=abs(lane);
    float arc=1.-sqrt(saturate(1.-x*x));
    float offset=band+clamp(8.*(a+shift),-6.,6.)+(8.*area-1.)*(1.-x*x)-2.8*lane*lane*lane;
    float width=(2.45+.55*area+(9.+4.*lane*area)*arc)*(1.-smoothstep(.95,1.03,x));
    float core=saturate(.5+(width*finish.bandWidth-abs(offset))*.95)*saturate(width*2.);
    float sinL=dot(tangent,l),sinV=dot(tangent,v);
    float3 perpL=l-tangent*sinL,perpV=v-tangent*sinV;
    float cosPhi=clamp(dot(perpL,perpV)*rsqrt(max(.0001,dot(perpL,perpL)*dot(perpV,perpV))),-1.,1.);
    float back=.5-.5*cosPhi;
    float longitudinalAngle=.5*(sinL+sinV);
    float cosTheta=sqrt(saturate(1.-sinL*sinL));
    float cuticle=.045+.012*area+.006*fiber;
    float R=longitudinal(longitudinalAngle+2.*cuticle,rough)*sqrt(1.-back);
    float TT=longitudinal(longitudinalAngle-cuticle,rough*.74)*back*back;
    float TRT=longitudinal(longitudinalAngle-4.*cuticle,rough*1.48)*(.24+.76*(1.-back));
    float3 tint=sqrt(max(.001,base));
    float3 key=direct*visibility*cosTheta;
    color+=fiberScatter(pigment,visibility,cosTheta,back,direct);
    color+=fill*float3(.085,.058,.12)*dark*longitudinal(band+4.,57.)*(1.-.67*occ);
    // Preserve the dark trough below the strip, especially at the temples.
    float lateral=abs(radial.x);
    float trough=(1.-smoothstep(52.,96.,delta.z))*(1.-bang);
    color*=1.-trough*(.06+.18*lateral);
    color*=1.+.026*fiber;
    float3 reflection=fill*.68+direct*(.23+.49*cel)+scene.bounce+scene.lamps;
    float stroke=core*(.60+.40*shine.x)*(.075+.925*cel)*(.85+.15*area);
    float sheen=wide*(.56+.44*shine.y)*(.51+.49*ridge);
    color+=reflection*finish.gains.x*flash*(
        finish.broadTint*sheen
        +finish.strokeTint*(stroke*finish.stroke));
    float thin=1.-smoothstep(.02,.095,s.n1.w);
    color+=key*(finish.gains.x*R*.024
        +finish.gains.y*TT*tint*(.078+.36*thin)
        +finish.gains.z*TRT*base*(.18+.34*wide));
    float flank=smoothstep(.2,.8,abs(u));
    color*=1.+(.155*ridge-.15*flank)*(1.-smoothstep(78.,182.,delta.z));
    float rim=pow(1.-saturate(facing),2.4)*(1.-occ);
    color+=rim*(.13*fill+.19*direct*smoothstep(-.14,.56,lit));
    color+=fill*float3(.016,.009,.021)*(1.-smoothstep(-25.,66.,delta.z));
    color+=base*sky.bounce*smoothstep(.2,.91,-n.z);
    color+=(base+.017)*scene.bounce+(base+.046+rim*.34)*scene.lamps+scene.shop;
    return max(0.,color);
}
