# Plasma Anime Hair Renderer

**To our knowledge, this is one of the internet’s first public demos to show real-time anime strand rendering in a game alongside its production solver and shader source.** We take the technique further in **Sunny Outbreak** with 27,532 individually shaded strands, 64 simulated lock guides, directional highlights, inked silhouettes and a feathered hairline. This repository includes the production guide solver and strand shaders, a replay of three real Vela locks, and in-engine captures.

## Latest sprint motion

[![Play the matched in-engine sprint comparison](docs/media/vela-sprint-motion-poster.jpg)](https://jerrysui1997.github.io/Plasma-Anime-Hair-Renderer/#motion)

[Watch the 16-second comparison](https://jerrysui1997.github.io/Plasma-Anime-Hair-Renderer/#motion). Both sides use the same Vela groom, sprint input, camera and lighting in Sunny Outbreak’s clean studio. The video shows a close orbit at full speed, the push-off and stride at one-third speed, and a fixed rear view through braking and settling.

The roots stay pinned to the head. The stride response ramps in after push-off, the upper locks lift with the head and shoulders, and four damped bends on each side carry motion down the lengths. The GPU curves the posed strands through the guide knots and blends a small amount of neighbouring guide motion into the edges of each lock. That keeps the outer strands moving with their own arcs as the groom fans out and settles. The visible strands, deep shadows and temporal history all follow the same deformation.

The updated solver and strand shaders are under [src](src). [Motion verification](docs/integration.md#sprint-motion-verification) covers the sampled body and garment contact checks and the DX12 measurements.

## Hair material study

[![Play the 18-second in-engine material reel](docs/media/vela-hair-materials-poster.jpg)](https://jerrysui1997.github.io/Plasma-Anime-Hair-Renderer/#materials)

[Watch the material reel](https://jerrysui1997.github.io/Plasma-Anime-Hair-Renderer/#materials) or [open the MP4](https://jerrysui1997.github.io/Plasma-Anime-Hair-Renderer/media/vela-hair-materials.mp4). Vela holds a neutral pose in Sunny Outbreak while the camera repeats the same studio orbit for six shader presets.

The original, matte, and lacquered violet finishes share the same strand pigment. They show the effect of longitudinal roughness and highlight width, strength, and tint. The strand shader also weights surface reflection, transmission, and internal reflection separately. Copper ombré and pearl silver vary pigment from root to tip. The black and teal finish dyes four guide locks while retaining the groom’s per-strand variation.

![Matched profile views of original violet, matte violet, lacquered violet, copper ombré, black with teal locks, and pearl silver](docs/media/vela-material-profile.jpg)

[Compare the same six finishes from the rear](docs/media/vela-material-rear.jpg) to see the gradient and accent locks across the full length.

## Guide and hairline debug montage

[![Play Vela’s in-engine hair footage and live debug views](docs/media/vela-in-engine-poster.jpg)](https://jerrysui1997.github.io/Plasma-Anime-Hair-Renderer/#montage)

[Watch the 25-second montage](https://jerrysui1997.github.io/Plasma-Anime-Hair-Renderer/#montage). Captured directly from Sunny Outbreak, it follows the corrected forehead roots and moving groom, then shows the same take with solved guides, fitted support knots, strand ownership and the root-feather and ink contributions.

## Guide-to-render demo

[Open the interactive demo](https://jerrysui1997.github.io/Plasma-Anime-Hair-Renderer/). To view it locally, clone or download the repository and open [docs/index.html](docs/index.html).

Scrub a run, stop, turn and jump. Compare the same three locks as nine guide knots and as 16 sampled follower paths per lock. Toggle the rest pose and fitted contact knots, then open the readout to see full lock counts and root and tip offsets in millimetres. Both diagrams use the same orthographic projection. The finished image is a fixed capture of the full groom under game lighting.

![Rear view of the final in-game groom, including its separated butterfly layers](docs/media/rear.jpg)

## Artist controls and runtime data

| Stage | Control and data |
| --- | --- |
| Authoring | [AniCharacter](https://github.com/JerrySui1997/AniCharacter) exposes lock spines, width, depth, twist, taper, clumping, layer order and density. Hairline arc, forward sweep, spread and lift set where the strands emerge and which way they flow. |
| Export | Each strand has 32 consecutive segments. A segment carries both endpoints, a frame vector at each end, pigment metadata, width and a packed lock/lane identifier. The animation path consumes 64 lock slots with nine head-local stations each. |
| Motion | The CPU solver uses the exported rest shape, head motion, spring and damping by lock, and fitted head and garment support limits. Longer lengths can receive chest-space drape and a posed sleeve adjustment. A matching Plasma Development SDK exposes the optional Standard Compute route. |
| Rendering | Guide offsets drive the visible, shadow and history passes. Projection builds screen-space visibility with depth and optical coverage. The resolve adds tangent-aligned reflection, transmission, internal reflection, directional opacity and lock contours. |
| Inspection | The browser exposes the rest and posed guide, follower paths, counts, pinning and contact knots. The game’s test workflow also exposes offscreen groom angles, per-pose strand/triangle contact checks and optional GPU guide readback. Plasma native hair assets have their own guide, group, LOD, root UV and lobe debug views. |

## Fixed forehead hairline

Brow sweeps 16 and 17 and short fillers 0 and 5 were refit from the centre part out to the temples. Each lock now spans approximately 63 mm laterally. The [strand resolve](src/Shaders/ThreadResolve.plShader) suppresses ink for the first 7 mm and restores it over the next 6 mm. Fine forehead strands fade in over their first 6 mm. This retains the soft root transition and the drawn separation lower down the locks.

![Three-quarter in-game capture of temple sweeps, directional highlights and separated layers](docs/media/profile.jpg)

## Build the replay

Windows, Visual Studio 2022 Build Tools with x64 C++ and the Plasma 0.13.1 Development SDK are required for the native replay. The browser demo runs from the supplied data with no SDK.

~~~powershell
./demo/Build.ps1
./demo/Build.ps1 -Engine 'C:/Path/To/Plasma/0.13.1' -Groom 'C:/Path/To/Player.sunny' -Output replay
~~~

The default command builds a three-lock procedural fixture and writes plasma-hair-build/trace.js. With a compatible local Sunny player, the second command uses its groom to generate the trace. To inspect the newly generated data, copy the docs folder, replace its trace.js with the generated file and open the copied index.html.

## Source and integration

- [PlayerHair.h](src/Native/PlayerHair.h) fits the guide rest positions and support planes and integrates motion in the head frame.
- [PlasmaHair.h](src/Native/PlasmaHair.h) and [ThreadGuides](src/Shaders/ThreadGuides.plShader) connect Plasma’s instance pool to the Sunny guide slots.
- [Strand shaders](src/Shaders) contain projection, deep opacity, contour, history and final lighting source.
- [Integration and verification notes](docs/integration.md) describe the buffer contract, dependencies and capture provenance.

The interactive player replays sampled CPU guide data from the original guide study. Running the full GPU renderer requires a Plasma render-graph host with Sunny’s scene and actor-light bindings.
