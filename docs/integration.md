# Integration and verification

The current solver and strand shaders are from Sunny Outbreak at a8a23447c703fd9b70325f8f026b1db5fbe80e0d. The original guide study and portraits were captured at 502d1ecac71ef9ffeee460a3da778563baf144e5.

## Guide and shader contract

The segment stream uses four float4s per record in the order a, b, n0 and n1. Consecutive segments share the same endpoint and encoded phase. The phase stores the lock number and its fractional lane. The high phase range marks strands eligible for distance thinning. The simulation averages endpoints 0, 4, …, 32 across each lock to fit its nine rest knots. The GPU uses those knots to deform the original 32-segment strands.

The Sunny pose buffer uses rows 6–8 for chest and 9–11 for head. Row 48 carries motion metadata, including time in the CPU input and the pose-valid marker in the GPU stream. Row 51 carries groom bounds. Row 52 begins the 64 × 9 head-local offsets. For eligible rear guides in the CPU path, the root’s fourth component packs two six-bit neighbour indices. Guide 0 retains its renderer fields and row 61 carries shared stride phase plus two when active. Moving rear knots carry the free radius in metres in their fourth component. The optional Plasma compute route retains its own weights and scatters corrected guide positions into the same slot layout.

The CPU fits head and garment support at load time, then drives the rear lengths from forward speed, head motion and posed sleeve clearance. The stride response ramps in with a 0.22 s time constant. [ThreadFlight](../src/Shaders/ThreadFlight.h) blends posed neighbours while respecting the strand’s own rest curve. The cubic B-spline correction is reduced near contact. Projection, deep shadows, resolve and history use shared strand endpoints. History uses the previous frame’s guide poses for reprojection.

The .plShader files use Plasma render-pass bindings, camera constants, and engine includes. A game host supplies PlayerRest, PlayerRig, screen-space visibility, deep opacity, history, atlas and outputs. ThreadResolve includes Sunny’s scene light adapter at Shaders/Debug/Sunport.h, which depends on the city light grid and scene lighting functions. The source here covers the hair passes and their shared camera projection helper. A standalone integration must provide that lighting adapter and schedule the passes on its own render graph.

## Capture and replay

The three images were produced in the installed Sunny Outbreak project by the supported DX12 Player capture hook, using the fitted Vela outfit and roots. Ten 1600 × 900 views passed offscreen checks. Street supplies the front portrait, Pause the three-quarter view, and Controls the rear photo. No groom override was active.

| Input | SHA-256 |
| --- | --- |
| Installed Player.sunny | A3D357954B6B820583F3D4C5CBC2946770D4CFE4460EFA0E55BDA74B3A639918 |
| ThreadResolve.plShader | 23DAD78556EBD17B7DC69DE67DC907FE902FB07C8CE35B55A6D4CC8B6FE0F03A |

The checked-in browser data stores three rear-lock samples from that asset and guide offsets from a 60 Hz CPU replay. The head and chest share their rotation during this sequence. The replay checks finite offsets, pinned roots, motion bounds, pause and teleport reset. It shows fitted knot constraints and inertial motion. Posed sleeve adjustment, live cloth and optional GPU simulation require their own runs.

The project’s full-body replay with the fitted groom found zero crossings on the four edited forehead locks over 190 poses. Rear locks still registered 2,023 contacts on frame 58. The forehead fix and full-body replay cover different portions of the groom.
The published replay samples locks 51, 31 and 50 from left to right in its head-local projection. The checked browser data contains 91 frames and 48 sampled paths in total.

## In-engine hair montage

The 25-second film consists of five windowless Sunny Outbreak DX12 takes at 1280 × 720 and 30 fps. Gameplay advances at 60 Hz. The beauty, guide and lock-color passes repeat the same control input and camera. The guide overlay reads the current CPU solver pose. White crosses are pinned roots. Yellow crosses indicate knots with fitted support planes.

The strand resolve uses the fourth component of pose row 54 for the optional capture diagnostics. Mode 4 colors the visible sample by its packed lock ID. Mode 5 displays root feathering in teal and contour contribution in pink. The capture host defaults this field to zero and keeps the normal shading active. The Sunny review host supplies the debug draw, camera and inputs.

The video uses the installed Player.sunny identified above. Its diagnostic ThreadResolve.plShader SHA-256 is F5EB1BE4F08D759D7FFF157F48B2C7D37627B1C18F1B058F8936C9AB4EF10863.


## Sprint motion verification

The 16-second comparison uses windowless Sunny Outbreak DX12 footage at 1280 × 720 per camera before layout. The left side uses motion revision `7582334` and the right side uses `a8a2344`. Both use the installed Vela groom, identical control input and the same studio cameras and lighting. The close orbit was captured at 60 fps and the fixed rear at 30 fps. The four-second source replay covers acceleration, sprint, braking and settling. The middle shot plays the original frames at one-third speed.

The native replay checked the skinned body and Jolt-simulated garment at 240 sampled sprint poses and 190 rooftop poses. Both replays reported zero intersecting strands at the sampled poses. Continuous collision and hair-on-hair contact were outside the measurement.

At 60 Hz the largest third finite difference of any moving rear-guide knot fell from 26.38 mm to 20.93 mm over the sustained sprint. This measures the largest abrupt change at that sampling rate. The 99th-percentile lower-length strand bend fell from 13.30° to 11.33° across 1,328,400 sampled angles. The 95th-percentile guide-tip third difference rose from 7.39 mm to 7.81 mm. These motion metrics compare `7582334` with the neighbour-blending change in `25b3aa3`. The later solver optimization produced matching guide outputs on the benchmark inputs.

GPU device timestamps on an RTX 5080 at 1280 × 720 compare the `25b3aa3` shaders with `a8a2344`, using the same instrumented native DLL. Only matching poses with complete timestamps on both sides contribute. These are pass times for this studio replay.

| Camera | Matched poses | Mean projection before | Mean projection after |
| --- | ---: | ---: | ---: |
| Close orbit | 220 | 1.577 ms | 1.309 ms |
| Fixed rear | 215 | 1.029 ms | 0.824 ms |

The standalone native replay also passed the pinned-root, finite-offset, pause and teleport checks for its procedural fixture and the installed Vela groom. The checked-in three-lock browser trace is an earlier guide inspection capture.
