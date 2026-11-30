# Sin and Spira Recomp workboard

The Windows x64 target is the standalone Rust host, with D3D12 and Vulkan through wgpu.

## Playable x64 baseline

- [x] Identify an upstream Windows x64 test package and replay the opening through the title on D3D12 and Vulkan.
- [x] Load a copied Steam save through the upstream test harness and capture a voiced field event.
- [x] Use scripted input to write and reload a manual save through the in-game menus.
- [ ] Verify interactive controls and a field-to-battle transition.
- [x] Capture matching 3840×2160 scene color and depth targets on D3D12 and Vulkan, with sampled runs below 4K at 2560×1440 and above it at 5120×2880.
- [x] Verify a complete 3840×2160 Besaid frame in headless GPU readbacks on both backends. The offscreen resize fix resolved the color/depth size mismatch seen in the first captures. [Resize fix](https://github.com/yutamago/ffx-rust/pull/69)
- [ ] Verify full GPU readbacks at the sampled resolutions below and above 4K, and repeat the checks across more scenes.
- [ ] Verify higher-resolution texture and UI image inputs independently of the render resolution. Record source dimensions and mip selection alongside the resulting image quality and memory cost.
- [ ] Compare gameplay, animation, scripted events, and audio timing with stock at 60, 90, 120, and 144 FPS and higher. Check frame pacing and displayed cadence on suitable hardware.
- [ ] Verify that the original game can be completed from a new game through the credits before starting the enhancements below.

## Ideas after gameplay parity

| Idea | First prototype | What to check |
| --- | --- | --- |
| Real cloth for Yuna’s sleeves | Simulate the long detached panels from their upper-arm ties. Use the original animated pose as a reference and fallback. | Keep the near-knee length at rest and broad raised-arm drape. Check arm and staff clearance during turns, running, and a summon pose. Look for clipping and unstable motion after a scene load or frame stall. |
| Day–night cycle | Give one outdoor area a visual clock with daylight, dusk, and night. Start with sky, lighting, shadows, and exposure. | Keep authored cutscene and interior lighting. Check the same area through a full cycle and confirm that scripts and gameplay timers stay in sync. |
| Dynamic weather | Try a repeatable clear-to-rain transition in one outdoor area, with rain, wind, and a wet-surface response. | Check shelter, visibility, and scene exit and re-entry. Confirm that weather leaves encounters and story progression at stock behavior. |

Stock pose references establish the sleeves’ silhouette. Their original motion system still needs verification.

Start with a separate opt-in toggle for each feature. Compare the same scene with the feature on and off across both backends. Use fixed simulation steps for cloth and interpolate between them so higher render rates preserve the same motion. Record frame times and memory before expanding beyond the first scene.
