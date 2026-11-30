#include <SDL3/SDL.h>

#include "fractional_cadence.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {
constexpr int kWidth = 1280;
constexpr int kHeight = 720;
constexpr int kSampleSeconds = 2;
constexpr std::uint64_t kNanosecondsPerSecond = 1'000'000'000;
constexpr unsigned kReadbackRowBytes = 256;
using Pixel = std::array<std::uint8_t, 4>;

[[noreturn]] void sdl_error(const char* operation) {
    throw std::runtime_error(std::string(operation) + ": " + SDL_GetError());
}

struct Runtime {
    Runtime() {
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            sdl_error("SDL_Init");
        }
    }
    ~Runtime() { SDL_Quit(); }
};

void clear_target(SDL_GPUCommandBuffer* command, SDL_GPUTexture* target, const Pixel& pixel) {
    SDL_GPUColorTargetInfo color{};
    color.texture = target;
    color.load_op = SDL_GPU_LOADOP_CLEAR;
    color.store_op = SDL_GPU_STOREOP_STORE;
    color.clear_color = {pixel[0] / 255.0F, pixel[1] / 255.0F, pixel[2] / 255.0F, 1.0F};
    SDL_EndGPURenderPass(SDL_BeginGPURenderPass(command, &color, 1, nullptr));
}

struct Gpu {
    SDL_GPUDevice* device = nullptr;
    SDL_GPUTexture* target = nullptr;
    SDL_GPUTransferBuffer* readback = nullptr;

    void initialize(const char* backend, bool offscreen) {
        device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_SPIRV,
                                     false, backend);
        if (!device) {
            sdl_error("SDL_CreateGPUDevice");
        }
        const char* driver = SDL_GetGPUDeviceDriver(device);
        if (!driver || std::string_view(driver) != backend) {
            throw std::runtime_error("SDL selected the wrong GPU backend.");
        }
        if (!offscreen) {
            return;
        }

        SDL_GPUTextureCreateInfo texture{};
        texture.type = SDL_GPU_TEXTURETYPE_2D;
        texture.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        texture.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        texture.width = kWidth;
        texture.height = kHeight;
        texture.layer_count_or_depth = 1;
        texture.num_levels = 1;
        texture.sample_count = SDL_GPU_SAMPLECOUNT_1;
        target = SDL_CreateGPUTexture(device, &texture);
        if (!target) {
            sdl_error("SDL_CreateGPUTexture");
        }

        SDL_GPUTransferBufferCreateInfo transfer{};
        transfer.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        transfer.size = kReadbackRowBytes;
        readback = SDL_CreateGPUTransferBuffer(device, &transfer);
        if (!readback) {
            sdl_error("SDL_CreateGPUTransferBuffer");
        }
    }

    ~Gpu() {
        if (readback) {
            SDL_ReleaseGPUTransferBuffer(device, readback);
        }
        if (target) {
            SDL_ReleaseGPUTexture(device, target);
        }
        if (device) {
            SDL_DestroyGPUDevice(device);
        }
    }

    void render(const Pixel& pixel, bool copy_pixel = false) const {
        SDL_GPUCommandBuffer* command = SDL_AcquireGPUCommandBuffer(device);
        if (!command) {
            sdl_error("SDL_AcquireGPUCommandBuffer");
        }

        clear_target(command, target, pixel);

        if (copy_pixel) {
            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(command);
            if (!copy) {
                SDL_CancelGPUCommandBuffer(command);
                sdl_error("SDL_BeginGPUCopyPass");
            }
            SDL_GPUTextureRegion region{};
            region.texture = target;
            region.w = 1;
            region.h = 1;
            region.d = 1;
            SDL_GPUTextureTransferInfo download{};
            download.transfer_buffer = readback;
            download.pixels_per_row = kReadbackRowBytes / 4;
            download.rows_per_layer = 1;
            SDL_DownloadFromGPUTexture(copy, &region, &download);
            SDL_EndGPUCopyPass(copy);
        }

        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
        if (!fence) {
            sdl_error("SDL_SubmitGPUCommandBufferAndAcquireFence");
        }
        const bool finished = SDL_WaitForGPUFences(device, true, &fence, 1);
        SDL_ReleaseGPUFence(device, fence);
        if (!finished) {
            sdl_error("SDL_WaitForGPUFences");
        }
    }

    void verify_pixel(const Pixel& expected) const {
        const auto* bytes = static_cast<const std::uint8_t*>(
            SDL_MapGPUTransferBuffer(device, readback, false));
        if (!bytes) {
            sdl_error("SDL_MapGPUTransferBuffer");
        }
        const bool match = std::equal(expected.begin(), expected.end(), bytes);
        SDL_UnmapGPUTransferBuffer(device, readback);
        if (!match) {
            throw std::runtime_error("The GPU readback does not match the final rendered frame.");
        }
    }
};

struct Window {
    SDL_GPUDevice* device;
    SDL_Window* handle = nullptr;
    bool claimed = false;

    void initialize(SDL_GPUPresentMode mode) {
        handle = SDL_CreateWindow("Native renderer presentation test", kWidth, kHeight, 0);
        if (!handle) {
            sdl_error("SDL_CreateWindow");
        }
        claimed = SDL_ClaimWindowForGPUDevice(device, handle);
        if (!claimed) {
            sdl_error("SDL_ClaimWindowForGPUDevice");
        }
        if (!SDL_WindowSupportsGPUPresentMode(device, handle, mode)) {
            throw std::runtime_error("The selected backend does not support this present mode.");
        }
        if (!SDL_SetGPUSwapchainParameters(device, handle, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode)) {
            sdl_error("SDL_SetGPUSwapchainParameters");
        }
    }

    ~Window() {
        if (claimed) {
            SDL_WaitForGPUIdle(device);
            SDL_ReleaseWindowFromGPUDevice(device, handle);
        }
        if (handle) {
            SDL_DestroyWindow(handle);
        }
    }

    void poll() const {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                throw std::runtime_error("The presentation test window closed.");
            case SDL_EVENT_WINDOW_MINIMIZED:
            case SDL_EVENT_WINDOW_OCCLUDED:
            case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
            case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
                throw std::runtime_error("The window or display mode changed during presentation.");
            }
        }
    }

    void present(const Pixel& pixel) const {
        poll();
        SDL_GPUCommandBuffer* command = SDL_AcquireGPUCommandBuffer(device);
        if (!command) {
            sdl_error("SDL_AcquireGPUCommandBuffer");
        }
        SDL_GPUTexture* swapchain = nullptr;
        if (!SDL_WaitAndAcquireGPUSwapchainTexture(command, handle, &swapchain, nullptr, nullptr)) {
            const std::string failure = SDL_GetError();
            SDL_CancelGPUCommandBuffer(command);
            throw std::runtime_error("SDL_WaitAndAcquireGPUSwapchainTexture: " + failure);
        }
        if (!swapchain) {
            SDL_CancelGPUCommandBuffer(command);
            throw std::runtime_error("The window did not supply a swap-chain image.");
        }
        clear_target(command, swapchain, pixel);
        if (!SDL_SubmitGPUCommandBuffer(command)) {
            sdl_error("SDL_SubmitGPUCommandBuffer");
        }
    }
};

struct SampleClock {
    std::uint8_t mode;
    std::uint64_t ticks = 0;
    unsigned state = 0;

    void advance(std::uint64_t origin, std::uint64_t now) {
        std::uint64_t due = 0;
        if (!ffx::native_render::elapsed_ticks(origin, now, mode, due)) {
            throw std::runtime_error("The sampled clock timeline is invalid.");
        }
        while (ticks < due) {
            state = (state + 17) & 255;
            ++ticks;
        }
    }
};

double percentile_95_ms(std::vector<std::uint64_t>& intervals) {
    std::sort(intervals.begin(), intervals.end());
    const std::size_t p95 = (intervals.size() * 95 + 99) / 100 - 1;
    return static_cast<double>(intervals[p95]) / 1'000'000.0;
}

bool clocks_match(const std::array<SampleClock, 2>& clocks) {
    constexpr std::array<std::uint64_t, 2> expected_ticks{119, 59};
    for (std::size_t i = 0; i < clocks.size(); ++i) {
        if (clocks[i].ticks != expected_ticks[i] || clocks[i].state != ((expected_ticks[i] * 17) & 255)) {
            return false;
        }
    }
    return true;
}

bool measure(const Gpu& gpu, int rate) {
    for (int frame = 0; frame < 12; ++frame) {
        gpu.render({static_cast<std::uint8_t>(frame), 0, 0, 255});
    }

    const int frame_count = rate * kSampleSeconds;
    std::vector<std::uint64_t> intervals;
    intervals.reserve(static_cast<std::size_t>(frame_count - 1));
    std::array<SampleClock, 2> clocks{{{1}, {2}}};
    std::uint64_t finished = 0;
    Pixel pixel{};
    const auto start = SDL_GetTicksNS();
    const auto sample_end = start + kSampleSeconds * kNanosecondsPerSecond;

    for (int frame = 1; frame <= frame_count; ++frame) {
        const auto deadline = start + static_cast<std::uint64_t>(frame) *
            kNanosecondsPerSecond / static_cast<unsigned>(rate);
        auto now = SDL_GetTicksNS();
        if (now < deadline) {
            SDL_DelayPrecise(deadline - now);
            now = SDL_GetTicksNS();
        }

        for (auto& clock : clocks) {
            clock.advance(start, std::min(now, sample_end));
        }
        pixel = {static_cast<std::uint8_t>(frame), static_cast<std::uint8_t>(frame >> 8),
                 static_cast<std::uint8_t>(clocks[0].state ^ clocks[1].state), 255};
        gpu.render(pixel, frame == frame_count);
        const auto completion = SDL_GetTicksNS();
        if (frame > 1) {
            intervals.push_back(completion - finished);
        }
        finished = completion;
    }

    gpu.verify_pixel(pixel);
    const double fps = static_cast<double>(frame_count) * kNanosecondsPerSecond /
        static_cast<double>(finished - start);
    const bool pass = std::abs(fps / rate - 1.0) <= 0.03 && clocks_match(clocks);
    std::cout << rate << '\t' << std::fixed << std::setprecision(2) << fps << '\t'
              << frame_count << '\t' << clocks[0].ticks << '\t' << clocks[1].ticks << '\t'
              << percentile_95_ms(intervals)
              << "\tverified\t" << (pass ? "PASS" : "FAIL") << '\n';
    return pass;
}

bool measure_window(const Window& window, int rate) {
    const SDL_DisplayID display = SDL_GetDisplayForWindow(window.handle);
    const auto* mode = SDL_GetCurrentDisplayMode(display);
    if (!mode) {
        sdl_error("SDL_GetCurrentDisplayMode");
    }
    std::cout << "display_mode=" << mode->w << 'x' << mode->h << '@' << mode->refresh_rate
              << "\trefresh_ratio=" << mode->refresh_rate_numerator << '/' << mode->refresh_rate_denominator
              << '\n';
    for (int frame = 0; frame < 12; ++frame) {
        window.present({static_cast<std::uint8_t>(frame), 0, 0, 255});
    }

    const auto sample_slots = static_cast<std::uint64_t>(rate * kSampleSeconds);
    std::vector<std::uint64_t> intervals;
    intervals.reserve(static_cast<std::size_t>(sample_slots - 1));
    std::array<SampleClock, 2> clocks{{{1}, {2}}};
    const auto start = SDL_GetTicksNS();
    const auto sample_end = start + kSampleSeconds * kNanosecondsPerSecond;
    std::uint64_t submitted = 0;
    auto last = start;
    for (std::uint64_t slot = 1; slot <= sample_slots;) {
        const auto deadline = start + slot * kNanosecondsPerSecond / static_cast<unsigned>(rate);
        const auto before_wait = SDL_GetTicksNS();
        if (before_wait < deadline) {
            SDL_DelayPrecise(deadline - before_wait);
        }
        const auto now = SDL_GetTicksNS();
        for (auto& clock : clocks) {
            clock.advance(start, std::min(now, sample_end));
        }
        window.present({static_cast<std::uint8_t>(slot), static_cast<std::uint8_t>(slot >> 8),
                        static_cast<std::uint8_t>(clocks[0].state ^ clocks[1].state), 255});
        const auto completion = SDL_GetTicksNS();
        if (submitted++ > 0) {
            intervals.push_back(completion - last);
        }
        last = completion;
        const auto elapsed_slots = std::min(completion - start, sample_end - start) *
            static_cast<unsigned>(rate) / kNanosecondsPerSecond;
        slot = std::max(slot, elapsed_slots) + 1;
    }
    if (!SDL_WaitForGPUIdle(window.device)) {
        sdl_error("SDL_WaitForGPUIdle");
    }
    window.poll();
    for (auto& clock : clocks) {
        clock.advance(start, sample_end);
    }
    const double fps = static_cast<double>(submitted) * kNanosecondsPerSecond /
        static_cast<double>(std::max(last, sample_end) - start);
    const bool pass = std::abs(fps / rate - 1.0) <= 0.03 && clocks_match(clocks);
    std::cout << "target_fps\tsubmission_fps\tsubmitted_frames\t59.94hz_ticks\t29.97hz_ticks\tp95_ms\tsubmission_result\n"
              << rate << '\t' << std::fixed << std::setprecision(2) << fps << '\t' << submitted
              << '\t' << clocks[0].ticks << '\t' << clocks[1].ticks << '\t';
    if (intervals.empty()) {
        std::cout << "n/a";
    } else {
        std::cout << percentile_95_ms(intervals);
    }
    std::cout << '\t' << (pass ? "PASS" : "FAIL") << '\n';
    return pass;
}
} // namespace

int main(int argc, char* argv[]) {
    if (argc < 2 || argc > 4 ||
        (std::string_view(argv[1]) != "direct3d12" && std::string_view(argv[1]) != "vulkan")) {
        std::cerr << "Usage: render_probe <direct3d12|vulkan> [fps [vsync|immediate]]\n";
        return 2;
    }

    int custom_rate = 0;
    if (argc >= 3) {
        const std::string_view requested(argv[2]);
        const auto* end = requested.data() + requested.size();
        const auto parsed = std::from_chars(requested.data(), end, custom_rate);
        if (parsed.ec != std::errc{} || parsed.ptr != end || custom_rate < 1 || custom_rate > 1000) {
            std::cerr << "fps must be an integer from 1 through 1000.\n";
            return 2;
        }
    }
    const std::string_view present_mode = argc == 4 ? argv[3] : "";
    if (argc == 4 && present_mode != "vsync" && present_mode != "immediate") {
        std::cerr << "Present mode must be vsync or immediate.\n";
        return 2;
    }

    try {
        const Runtime runtime;
        Gpu gpu;
        gpu.initialize(argv[1], present_mode.empty());
        const auto properties = SDL_GetGPUDeviceProperties(gpu.device);
        std::cout << "backend=" << SDL_GetGPUDeviceDriver(gpu.device)
                  << "\tgpu=" << SDL_GetStringProperty(properties, SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown");
        if (!present_mode.empty()) {
            std::cout << "\tworkload=1280x720_window_clear\tpresent_mode=" << present_mode << '\n';
            Window window{gpu.device};
            window.initialize(present_mode == "vsync" ? SDL_GPU_PRESENTMODE_VSYNC : SDL_GPU_PRESENTMODE_IMMEDIATE);
            return measure_window(window, custom_rate) ? 0 : 1;
        }
        std::cout << "\tworkload=1280x720_offscreen_clear\n";
        std::cout << "target_fps\tcompleted_fps\tgpu_frames\t59.94hz_ticks\t29.97hz_ticks\tp95_ms\treadback\tresult\n";
        if (custom_rate) {
            return measure(gpu, custom_rate) ? 0 : 1;
        }
        bool passed = true;
        for (const int rate : {60, 90, 120, 144, 240}) {
            passed = measure(gpu, rate) && passed;
        }
        return passed ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
