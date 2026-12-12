# Skeletal actors and customization

This is an incremental modern-OpenGL actor path. Existing `Load_Mesh`, `Load_Asset`, sprite animation and static shader commands retain their behavior. Actor exports are optional; unsupported plugins report an error only when an actor command is requested. The legacy plugin does not implement actors.

## Build and run

Build `Modules/Appeal_Module_Graphics` and `Plugins/Graphics/Appeal_SDL2_Modern_OpenGL_Graphics` with their existing Makefiles. The actor importer vendors cgltf **v1.15** (MIT), including its license, in the modern plugin's `src/vendor`. It does not require Assimp and does not change the static importer. Upstream: https://github.com/jkuhlmann/cgltf/tree/v1.15.

With the Graphics examples selected as the resource folder, run `Appeal.exe Examples/Graphics/Actor_Editor`. Bananas also has a standalone entry at `Appeal/Utilities/Game_Editor/Actor_Editor/Main.Appeal`. It deliberately selects the modern plugin before opening windows. Do not switch plugins after creating windows or GPU resources. The existing Bananas launcher still uses its existing backend; its menu has not been changed.

The example shows two original, CC0, block-style starter humans with a shared 11-joint skeleton, UV convention, `Idle`/`Wave` clips and `Shoulder_Width` morph. They are development assets with rigid segment weights, not finished anatomical characters or production clothing rigs. Their reproducible generator is `Plugins/Graphics/Appeal_SDL2_Modern_OpenGL_Graphics/Tests/Generate_Actor_Fixtures.py`.

## Commands

The optional modern-plugin `Try_Load_Texture Name File` returns 1/0 and retains
the old named texture on failure. Existing `Load_Texture` keeps its void API and
now uses the same transactional loader. `Actor_Info Actor Model` returns its
mesh-relative model reference. `Actor_Materials Actor Description` returns 1/0
and applies a whole material set atomically. Description is newline-separated
`slot "loaded texture name" r g b` rows. Empty texture names use the color alone;
duplicate/invalid slots, colors or unavailable textures roll back the whole set.
Failure details are available through `Actor_Info Actor Diagnostics`. Texture
ownership stays with the caller. Older plugins can omit these optional exports.

```text
Graphics Load_Actor Hero Actors/Male_Base.glb
Graphics Play_Actor_Clip Hero Idle 0
Graphics Play_Actor_Clip Hero Wave 0.25
Graphics Step_Actor Hero 0.016666667
Graphics Seek_Actor Hero 0.5
Graphics Actor_Playback Hero 1.25 1 1
Print (Graphics Actor_Info Hero Clips)
Print (Graphics Actor_Info Hero Nodes)
Print (Graphics Actor_Info Hero Materials)
Print (Graphics Actor_Info Hero Time)
Print (Graphics Actor_Info Hero Clip)
Graphics Set_Actor_Morph Hero Shoulder_Width 0.7
Graphics Set_Actor_Proportion Hero Head 1.1 1.0 1.0
Graphics Load_Texture Blue_Cloth Clothing/Blue.png
Graphics Actor_Material Hero 0 Blue_Cloth 1 1 1
Graphics Attach_Actor Hero Hammer Right_Hand
Graphics Detach_Actor Hero Hammer
Graphics Save_Actor_Profile Hero Player.profile
Graphics Load_Actor_Profile Hero Player.profile
Graphics GUI_Begin_Window "Player customization"
Graphics GUI_Actor_Editor Hero
Graphics GUI_End_Window
```

`Load_Actor` paths are relative to the existing Graphics mesh folder. It preserves nodes, parent transforms, inverse bind matrices, normalized four-component joint weights, material references and embedded animation clips. It loads triangles from the selected glTF scene. Import failures throw diagnostics and retain the previous named actor; they do not silently substitute a cube.

`Play_Actor_Clip` takes a clip name and blend duration in seconds. Blending interpolates from the captured current local pose to the advancing destination clip. It is a transition from a frozen source pose, not an animation graph with two independently advancing clips. Translation/scale use linear interpolation; rotation uses shortest-path quaternion slerp. glTF LINEAR, STEP and CUBICSPLINE channels, including animated morph weights, are sampled. Missing channels retain bind values. Each loaded actor owns independent playback state.

`Actor_Playback` arguments after the name are speed, loop (0/1), and playing (0/1). Nonnegative speed and explicit delta time are required. Pausing prevents `Step_Actor` from advancing. A nonlooping clip holds its last pose. Seeking cancels the current transition. **Rendering does not advance actor time.** Games must call `Step_Actor` once per simulation tick; offline renderers can seek or step once per frame without wall-clock drift. The example uses elapsed milliseconds.

Skinning runs in the built-in vertex shader; joint matrices and inverse-transpose normals are applied there. Morph position/normal deltas are combined on the CPU before skinning. This first renderer supports at most **60 joints per skin and four influences per vertex** and rejects larger skins/additional influence sets. The limit stays within the OpenGL 3.3 minimum uniform budget. Actor rendering uses the built-in lit surface shader. Static custom shaders retain their existing interface.

Material slots accept loaded texture names and RGB multipliers in 0..1. Embedded GLB and external base-color images are decoded using SDL_image when a GL context exists. The first base-color UV set is used. Morph controls accept 0..1; bone proportion multipliers accept 0.1..4. Values affect the selected actor only. Attachments use a named node's current world transform plus the child asset's local transform. One attachment level is supported; cycles and multiple parents are rejected. Shared wardrobe skin retargeting is not implemented.

The ImGui control queues into the existing GUI lifecycle. It exposes clips, pause, loop, speed, timeline, morph sliders, node scales, material colors and loaded texture selection. It can be embedded in a game's character-creation screen using the same API. Versioned text profiles save model reference and customization values, not duplicated geometry. Referenced textures must already be loaded on restoration. Invalid profiles roll back without losing current customization. Attachment configuration and playback state are not serialized.

## Verified here

Windows build and real OpenGL rendering, analytical hierarchy/bind-pose/weight checks, quaternion interpolation, LINEAR/STEP/CUBICSPLINE and animated morph sampling, pause/loop behavior, frozen-source blends, independent actors, a measured 32-pixel weighted skin displacement, morph displacement, profile round trip/rollback, starter models, attachment cycle rejection, the queued ImGui panel, and an actual Appeal script-host smoke test. Existing sprite animation, GUI image and static mesh/shader rendering regressions also passed.

Run `python Plugins/Graphics/Appeal_SDL2_Modern_OpenGL_Graphics/Tests/Run_Actor_Tests.py`. The CPU test is portable; its Windows runner also tests the built DLL in a real OpenGL context. Run `python Tests/Actor_Integration_Tests.py` for the script host and recorder checks. Linux compilation/rendering and Kdenlive import have not been tested in this session.

## Deferred

### Engineering follow-up, 2026-12-05

`Actor_Info Hero Clip_Durations` lists index, quoted clip name and duration in import order. `Actor_Info Hero Diagnostics` returns image-load warnings, also shown in the editor. Invalid morph dimensions, zero rotations, nonfinite node transforms, non-increasing key times and inconsistent animation outputs now fail during import.

The reusable panel includes a sorted model picker rooted at the configured mesh folder and editable profile path with load/save feedback. Relative profile paths use the working directory; success feedback displays the absolute path. Model selection preserves placement/orientation and starts fresh customization/playback. The texture combo lists already loaded Graphics textures.

GPU regression now uses a retained test framebuffer. Front-buffer reads returned black in this Windows session; swapped back buffers are undefined. This does not implement runtime offscreen recording. Default-window recording still needs portable retained-frame capture and decoded-pixel validation.

Proposals only: external clips should declare rig version, hierarchy/rest transforms, units and axes; initially require exact shared-rig matching. Keep root motion in the pose by default; opt-in extraction needs defined loop/seek/blend delta behavior. Keep frozen-source transitions compatible until an explicit two-advancing-clip mode is agreed. A wardrobe contract must distinguish rigid attachments from deforming garments and specify exact rig/rest/inverse-bind identity plus compatible body morphs. Joint names alone cannot establish garment compatibility. None of these proposals adds a public API yet.

Production human topology, facial morph libraries, unrestricted landmark dragging, IK, animation retargeting/external animation files, layered/additive animation graphs, root-motion extraction, skinned clothing sharing, nested attachments, larger joint palettes, more than four influences, GPU morph accumulation, PBR/normal maps/alpha modes/texture transforms, data-URI images and required glTF extensions/compressed geometry. Sparse indices are not supported. Morph accessors use cgltf's unpacker, including sparse deltas. Missing normals currently use an up-facing fallback. The block assets need Blender refinement before use as finished people.
