// Shared with the native strand/triangle replay. The seed uses the original fibre ID at every LOD.
#ifdef SUNNY_FLIGHT_TEST
using FlightVector=plVec3;
using FlightPoint=plVec4;
using FlightID=unsigned;
#else
#define FlightVector float3
#define FlightPoint float4
#define FlightID uint
#endif

float flightSeed(FlightID id){
    FlightID seed=(id+1u)*747796405u;
    seed=(seed^(seed>>16u))*277803737u;
    return float(seed>>16u)/32768.f-1.f;
}

float flightEase(float x){
    x=x<0.f?0.f:(x>1.f?1.f:x);
    return x*x*(3.f-2.f*x);
}

FlightID flightNeighbour(float pair,float phase){
    FlightID id=FlightID(phase);
    if(id<2u || pair==0.f)return id;
    return (phase-float(id))<.5f?(FlightID(pair)&63u):(FlightID(pair)>>6u);
}

// Borrow the neighbouring guide's motion at knot seven without attracting either lock to the other's rest shape.
FlightVector flightShear(float phase,FlightPoint a,FlightPoint b){
    float lane=phase-float(FlightID(phase));
    float weight=flightEase(lane<.5f?1.f-2.f*lane:2.f*lane-1.f);
    float free=flightEase(a.w*16.f)*flightEase(b.w*16.f);
    FlightVector d=FlightVector(b.x-a.x,b.y-a.y,b.z-a.z);
    return d*(.27f*free*weight/sqrt(.005625f+d.x*d.x+d.y*d.y+d.z*d.z));
}

FlightVector threadFlight(FlightID strand,float lockPhase,float clock,float knot,float radius,FlightVector shear){
    float grain=flightSeed(strand);
    float tuft=flightSeed(strand>>4u);
    float loose=tuft*tuft;
    loose*=loose;
    loose*=loose;
    loose*=loose;
    loose*=loose;
    float wisp=grain*grain;
    wisp*=wisp;
    wisp*=wisp;
    wisp*=wisp;
    wisp*=wisp;
    wisp*=wisp;
    wisp*=wisp;
    float lane=lockPhase-float(FlightID(lockPhase))-.5f;
    // The combed tip spans are shorter. Slow the phase change there to avoid curling a short link backwards.
    float travel=knot-4.f-.78f*flightEase((knot-5.f)/3.f);
    float wake=clock+1.71f*float(FlightID(lockPhase))-(.47f+.11f*lane)*travel;
    // Close neighbours arc together. A sparse fringe peels off the crest with its own lag.
    float drift=lane*1.87f+grain*(.012f+.68f*wisp)+tuft*(.085f+.72f*loose);
    float curl=sin(wake+drift);
    float crosswind=cos(wake+drift*1.2f);
    float stray=loose+wisp-loose*wisp;
    float spread=.37f+.33f*stray;
    // A lock sweeps furthest at its centre. Stagger its edges without tying the flyaways back into the tip.
    float edge=2.f*(lane<0.f?-lane:lane);
    float lead=(1.f-stray)*flightEase((knot-4.f)*.25f)*(.39f*(.5f-edge)+.035f*tuft);
    float x=.39f*crosswind*spread+.08f*lane+.006f*grain;
    float y=-.18f+.05f*lane-.11f*wisp-.09f*loose-lead;
    float z=.61f*curl*spread+.055f*lane+.006f*grain-.45f*lead;
    return (FlightVector(x,y,z)+shear*flightEase((knot-3.f)*.25f))*radius;
}

// Evaluate the posed fibre itself. A uniform cubic B-spline gives adjoining spans the same tangent and curvature.
FlightPoint flightSpline(FlightPoint p,FlightPoint prev,FlightPoint a,FlightPoint b,FlightPoint next,float k,float t){
    float u=1.f-t;
    float l=u*u*u*(1.f/6.f),r=k<7.f?t*t*t*(1.f/6.f):0.f;
    FlightPoint curve=prev*l+a*(u-2.f*l+r)+b*(t-2.f*r+l)+next*r;
    float weight=flightEase((k+t-2.f)*.5f)*flightEase(p.w*60.f);
    return p*(1.f-weight)+curve*weight;
}

// Round the corners of the free guide with cubic B-spline weights. Fade the correction at contact.
FlightVector flightCurve(FlightVector prev,FlightVector a,FlightVector b,FlightVector next,
                         float left,float right,float t){
    float u=1.f-t;
    return ((prev-a*2.f+b)*(u*u*u*left)+(a-b*2.f+next)*(t*t*t*right));
}
