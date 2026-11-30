# Sin and Spira Recomp

**Windows x64 compatibility testing for Steam Final Fantasy X HD Remaster.**

Sin and Spira tests the upstream Rust engine on Windows x64. The goal is playable Direct3D 12 and Vulkan at 60, 90, 120, 144 FPS and higher with stock gameplay timing. This repository also contains independent C++20 GPU and timing probes. [Upstream ffx-rust project](https://github.com/yutamago/ffx-rust)

![Sin and Spira Recomp offscreen renderer probe results on Direct3D 12 and Vulkan](docs/screenshots/renderer-probe.png)

## What works today

| Component | Verified behavior |
| --- | --- |
| Direct3D 12 and Vulkan | Both SDL3 GPU backends completed offscreen clears at 60, 90, 120, 144, 165, and 240 FPS targets on an RTX 4090. The probe checks a GPU fence and reads back a pixel. |
| Fractional timing | Independent sample clocks reached 119 and 59 ticks, respectively, over the same two-second simulation window. |
| Windowed submission | Both backends also passed swap-chain submission tests. Measuring displayed frames requires per-swap-chain telemetry. |
| Steam save format | The read-only x64 checker validated the container size and both CRC copies in 109 existing FFX saves. |

The image shows measurements from the standalone offscreen workload. Testing the game requires an installed Steam copy.

## Headless x64 compatibility test

Using Steam build 25501027, the Windows x64 test package reached the title in a scripted 1080p replay on both scene backends. The separate UI renderer used Vulkan in both runs. Scripted tests also loaded a copied Steam save, played Wakka’s Besaid event, and in a separate scene wrote and reloaded a manual save through the in-game menus. The two Besaid audio captures matched throughout the 24.33-second marked interval. [Upstream test package](https://github.com/yutamago/ffx-rust/actions/runs/46321967242)

With the offscreen resize fix, the standalone Rust host rendered a Besaid frame at 3840×2160 on both D3D12 and Vulkan. GPU readback verified the final frame, and draw captures verified the matching internal color and depth targets. Texture and UI asset resolution checks are still pending. [Resize fix](https://github.com/yutamago/ffx-rust/pull/69) · [Capture analyzer](https://github.com/yutamago/ffx-rust/pull/68)

Real-clock opening tests covered targets of 60, 90, 120, 144, and 165 FPS. All missed their targets in the sampled opening intervals. At 144 FPS, the instrumented runs reported 86.7 FPS on D3D12 and 103.6 FPS on Vulkan. Offscreen testing measures host-side frame pacing. Measuring displayed cadence requires a separate display test. [Upstream FPS telemetry](https://github.com/yutamago/ffx-rust/blob/a43fa83ce/docs/fps-unlock.md#use)

## Run the renderer probe

Use Windows x64, PowerShell 7, `clang++` from LLVM-MinGW, and the x64 MinGW SDK from the official SDL 3.4.20 release. Extract `SDL3-devel-3.4.20-mingw.tar.gz` and point `-SdlSdk` at its `x86_64-w64-mingw32` directory. [Official SDL package](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.20)

```powershell
$sdk = '<extracted SDL SDK>\x86_64-w64-mingw32'
$build = Join-Path $PWD 'build\renderer'
.\native-render\Build-RenderProbe.ps1 -SdlSdk $sdk -OutputDirectory $build
.\native-render\Run-RenderProbe.ps1 -ProbeDirectory $build
```

The default run is offscreen. Add `-Fps 165` to check one rate. Add `-Fps 144 -PresentMode vsync` to open a window and measure submissions at one rate. Use a new output directory for each build.

## Check Steam saves

The save checker reads numbered `ffx_NNN` files and prints aggregate counts. It leaves the input files untouched. [Save format reference](https://github.com/mrhappyasthma/Final-Fantasy-X-HD-Cross-platform-Save-Converter/blob/main/Modules/checksum.py)

```powershell
New-Item -ItemType Directory -Force .\build | Out-Null
clang++ --target=x86_64-w64-windows-gnu -std=c++20 -O2 -municode -static-libgcc -static-libstdc++ `
  .\steam-save\verify_steam_save.cpp -o .\build\verify-steam-save.exe
.\build\verify-steam-save.exe '<directory containing the numbered FFX saves>'
```

## Project status

Steam FFX ships as x86. The upstream Windows x64 package is an early test build. Interactive controls, stable real-time performance, and a complete playthrough remain open. [Upstream player guide](https://github.com/yutamago/ffx-rust/blob/main/docs/player.md) · [recomp.fyi metadata](.recomp.json)

The workboard puts original gameplay and progression first, including a full playthrough, existing Steam save support, and timing checks on both GPU backends before any weather, day–night, or cloth features begin. [Workboard](docs/WORKBOARD.md)
