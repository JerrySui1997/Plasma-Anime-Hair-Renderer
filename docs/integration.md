# Integration and verification

The source snapshot is Sunny Outbreak at 502d1ecac71ef9ffeee460a3da778563baf144e5.

## Guide and shader contract

The segment stream uses four float4s per record in the order a, b, n0 and n1. Consecutive segments share the same endpoint and encoded phase. The phase stores the lock number and its fractional lane. The high phase range identifies groups eligible for distance thinning. The simulation averages endpoints 0, 4, …, 32 across the lock to construct its nine rest stations. Each visible segment interpolates endpoint displacement between the enclosing stations.

The Sunny pose buffer uses rows 6–8 for chest and 9–11 for head. Row 48 carries motion metadata, including time in the CPU input and the pose-valid marker in the GPU stream. Row 51 carries groom bounds. Row 52 begins the 64 × 9 head-local offsets. The optional compute route makes active locks into nine-point Plasma guide proxies and scatters corrected results into the same slot layout. Joint indices and offset limits in the production drape path correspond to Sunny’s character format.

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
