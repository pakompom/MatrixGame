// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#include "Material.hpp"
#include "Test.hpp"
#include <cstring>
#include <iostream>

using namespace Matrix::Render;

namespace {
void pixels() {
    CHECK(mipCount(8, 2, 0) == 4);
    CHECK(mipCount(1, 1, 10) == 1);
    rejects<std::runtime_error>([] { mipCount(0, 256, 1); });
    Pixels p{1, 2, 1, D3DFMT_A8R8G8B8, SG_PIXELFORMAT_NONE, {1,2,3,4,5,6,7,8}};
    const Bytes expected{7,6,5,8,3,2,1,4};
    CHECK(p.rgba(true) == expected);
    p.format = D3DFMT_A8;
    p.bytes = {12, 34};
    const Bytes alpha{255,255,255,12,255,255,255,34};
    CHECK(p.rgba(false) == alpha);
    p.bytes.pop_back();
    rejects<std::runtime_error>([&] { p.rgba(false); });
}

void blockCompression() {
    // A red BC1 block, with the bottom mip levels missing. Native BC
    // sampling can retain it for one mip. Requesting the full chain also
    // exercises the GLES/software fallback, where small blocks are cropped.
    Bytes dds(128 + 8);
    std::memcpy(dds.data(), "DDS ", 4);
    dds[4] = 124;
    dds[12] = dds[16] = 4;
    dds[76] = 32;
    dds[80] = 4;
    std::memcpy(dds.data() + 84, "DXT1", 4);
    dds[129] = 0xf8;
    auto native = decode(dds, 1);
    CHECK(native.blocks == SG_PIXELFORMAT_BC1_RGBA && native.bytes.size() == 8);
    auto chain = decode(dds, 0);
    CHECK(chain.levels == 3 && chain.bytes.size() == 4 * (16 + 4 + 1));
    auto rgba = chain.rgba(false);
    for (size_t i = 0; i < rgba.size(); i += 4) {
        CHECK(rgba[i] == 255 && !rgba[i+1] && !rgba[i+2] && rgba[i+3] == 255);
    }

    dds[87] = '3';
    rejects<std::runtime_error>([&] { decode(dds, 1); });
    dds.insert(dds.begin() + 128, 8, 0x7f);
    auto filled = decode(dds, 0, SG_PIXELFORMAT_BC2_RGBA);
    CHECK(filled.blocks == SG_PIXELFORMAT_BC2_RGBA && filled.bytes.size() == 48);
    CHECK(std::equal(dds.begin() + 128, dds.end(), filled.bytes.begin()));
    filled.decompress();
    for (size_t i = filled.offset(1); i < filled.bytes.size(); i += 4) {
        CHECK(filled.bytes[i + 2] == 255);
        CHECK(filled.bytes[i + 3] == 187); // average of 255 and 119
    }
    auto bc2 = decode(dds, 1);
    bc2.decompress();
    CHECK(bc2.bytes[3] == 255 && bc2.bytes[7] == 119);
    dds[87] = '5';
    dds[128] = 80;
    dds[129] = 10;
    dds[130] = 2;
    auto bc3 = decode(dds, 1);
    bc3.decompress();
    CHECK(bc3.bytes[3] == 70 && bc3.bytes[7] == 80);

    // A grayscale ramp spans all four BC1 palette entries. Even the
    // one-pixel mip must be a complete block with opaque samples.
    dds.assign(128 + 4 * 4 * 3, 0);
    std::memcpy(dds.data(), "DDS ", 4);
    dds[4] = 124;
    dds[12] = dds[16] = 4;
    dds[76] = 32;
    dds[80] = 0x40;
    dds[88] = 24;
    dds[94] = dds[97] = dds[100] = 255;
    for (int i = 0; i < 16; ++i) std::memset(dds.data() + 128 + i * 3, (i % 4) * 85, 3);
    auto terrain = decode(dds, 0, SG_PIXELFORMAT_BC1_RGBA);
    CHECK(terrain.blocks == SG_PIXELFORMAT_BC1_RGBA && terrain.bytes.size() == 24);
    terrain.decompress();
    auto original = decode(dds, 0);
    CHECK(std::equal(original.bytes.begin(), original.bytes.begin() + 64, terrain.bytes.begin()));
    for (size_t i = 3; i < terrain.bytes.size(); i += 4) CHECK(terrain.bytes[i] == 255);
}

void fileTexture(Device& device) {
    // BC1 without mipmaps expands to a larger full color mip chain.
    // After upload only the smaller source needs to remain in memory.
    Bytes dds(128 + 32);
    std::memcpy(dds.data(), "DDS ", 4);
    dds[4] = 124;
    dds[12] = dds[16] = 8;
    dds[76] = 32;
    dds[80] = 4;
    std::memcpy(dds.data() + 84, "DXT1", 4);
    for (size_t i = 129; i < dds.size(); i += 8) dds[i] = 0xf8;
    Texture* texture;
    CHECK(D3DXCreateTextureFromFileInMemoryEx(&device, dds.data(), UINT(dds.size()), 0, 0, 0, 0,
          D3DFMT_UNKNOWN, D3DPOOL_MANAGED, 0, 0, 0, nullptr, nullptr, &texture) == S_OK);
    const auto& image = *texture->image();
    texture->PreLoad();
    CHECK(image.encoded == dds && image.pixels.bytes.empty());
    CHECK(texture->AddDirtyRect(nullptr) == S_OK);
    texture->PreLoad();
    CHECK(image.encoded == dds && image.pixels.bytes.empty());
    D3DLOCKED_RECT lock{};
    CHECK(texture->LockRect(3, &lock, nullptr, 0) == S_OK);
    auto* pixel = static_cast<std::uint8_t*>(lock.pBits);
    CHECK(pixel[2] == 255 && !pixel[1] && !pixel[0]);
    pixel[1] = 47;
    CHECK(texture->UnlockRect(3) == S_OK);
    texture->PreLoad();
    CHECK(image.encoded.empty());
    CHECK(texture->LockRect(3, &lock, nullptr, D3DLOCK_READONLY) == S_OK);
    CHECK(static_cast<std::uint8_t*>(lock.pBits)[1] == 47);
    CHECK(texture->UnlockRect(3) == S_OK);
    texture->Release();
}

void materials() {
    std::array<Stage, MaxStages> stages{};
    auto layer = [&](unsigned i, DWORD op, DWORD a, DWORD b, DWORD alpha) {
        auto& s = stages[i];
        s[D3DTSS_COLOROP] = op;
        s[D3DTSS_COLORARG1] = a;
        s[D3DTSS_COLORARG2] = b;
        s[D3DTSS_ALPHAOP] = D3DTOP_SELECTARG1;
        s[D3DTSS_ALPHAARG1] = alpha;
        s[D3DTSS_RESULTARG] = D3DTA_CURRENT;
    };

    layer(0, D3DTOP_MODULATE, D3DTA_TEXTURE, D3DTA_DIFFUSE, D3DTA_TEXTURE);
    layer(1, D3DTOP_MODULATE, D3DTA_TFACTOR, D3DTA_CURRENT, D3DTA_CURRENT);
    auto plan = classify(stages, 2);
    CHECK(plan.program == Program::Modulate && plan.rgb == (Factor | Diffuse | TextureSample));
    CHECK(plan.alpha == TextureSample && plan.slots() == 1);
    // Duplicate factors and complements must go through the full combiner.
    stages[1][D3DTSS_COLORARG1] = D3DTA_DIFFUSE;
    CHECK(classify(stages, 2).program == Program::Combiner);
    stages[1][D3DTSS_COLORARG1] = D3DTA_TFACTOR | D3DTA_COMPLEMENT;
    CHECK(classify(stages, 2).program == Program::Combiner);

    layer(0, D3DTOP_SELECTARG1, D3DTA_CURRENT, D3DTA_CURRENT, D3DTA_TEXTURE);
    layer(1, D3DTOP_MODULATE2X, D3DTA_TEXTURE, D3DTA_DIFFUSE, D3DTA_CURRENT);
    layer(2, D3DTOP_BLENDTEXTUREALPHA, D3DTA_TEXTURE, D3DTA_CURRENT, D3DTA_CURRENT);
    plan = classify(stages, 3);
    CHECK(plan.program == Program::Surface && plan.surface == SurfaceMode::Shore && plan.samples(2, 3));
    std::swap(stages[2][D3DTSS_COLORARG1], stages[2][D3DTSS_COLORARG2]);
    CHECK(classify(stages, 3).program == Program::Combiner);

    layer(0, D3DTOP_SELECTARG1, D3DTA_TEXTURE, D3DTA_CURRENT, D3DTA_CURRENT);
    layer(1, D3DTOP_MODULATE, D3DTA_TEXTURE, D3DTA_CURRENT, D3DTA_CURRENT);
    stages[1][D3DTSS_RESULTARG] = D3DTA_TEMP;
    layer(2, D3DTOP_MODULATE, D3DTA_TEXTURE, D3DTA_DIFFUSE, D3DTA_TEXTURE);
    layer(3, D3DTOP_ADD, D3DTA_TEMP, D3DTA_CURRENT, D3DTA_CURRENT);
    plan = classify(stages, 4);
    CHECK(plan.program == Program::Surface && plan.surface == SurfaceMode::Reflection && plan.rgb == 0);
    stages[1][D3DTSS_RESULTARG] = D3DTA_CURRENT;
    CHECK(classify(stages, 4).program == Program::Combiner);
}

unsigned errors;
MatrixRenderDevice host{0, 0, [] { sg_commit(); ++host.frame; }};
void setup() {
    sg_desc desc{};
    desc.uniform_buffer_size = 8 * 1024;
    desc.environment.defaults.color_format = SG_PIXELFORMAT_RGBA8;
    desc.environment.defaults.depth_format = SG_PIXELFORMAT_DEPTH_STENCIL;
    desc.environment.defaults.sample_count = 1;
    desc.logger.func = [](const char*, uint32_t level, uint32_t item, const char* message, uint32_t, const char*, void*) {
        if (level > 1) return;
        ++errors;
        std::cerr << "Sokol error " << item << ' ' << (message ? message : "") << '\n';
    };
    sg_setup(desc);
    CHECK(sg_isvalid());
    ++host.generation;
}

void render() {
    setup();
    MatrixRenderTarget target{};
    target.pass.swapchain.width = target.width = 64;
    target.pass.swapchain.height = target.height = 64;
    target.pass.swapchain.color_format = target.color = SG_PIXELFORMAT_RGBA8;
    target.pass.swapchain.depth_format = SG_PIXELFORMAT_DEPTH_STENCIL;
    target.pass.swapchain.sample_count = target.samples = 1;
    target.device = &host;
    target.generation = host.generation;
    initialize(64, 64, &target);
    Device device;
    fileTexture(device);
    Texture* image;
    CHECK(device.CreateTexture(8, 8, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &image, nullptr) == S_OK);
    D3DLOCKED_RECT lock{};
    CHECK(image->LockRect(0, &lock, nullptr, 0) == S_OK);
    std::memset(lock.pBits, 255, 8 * lock.Pitch);
    CHECK(image->UnlockRect(0) == S_OK);

    Texture* offscreen;
    CHECK(device.CreateTexture(8, 8, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A4R4G4B4,
                               D3DPOOL_DEFAULT, &offscreen, nullptr) == E_FAIL);
    CHECK(device.CreateTexture(8, 8, 2, D3DUSAGE_RENDERTARGET, D3DFMT_A8,
                               D3DPOOL_DEFAULT, &offscreen, nullptr) == E_FAIL);
    CHECK(device.CreateTexture(8, 8, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8,
                               D3DPOOL_DEFAULT, &offscreen, nullptr) == S_OK);
    CHECK(device.UpdateTexture(image, offscreen) == E_FAIL);
    CHECK(offscreen->LockRect(0, &lock, nullptr, 0) == E_FAIL);
    offscreen->PreLoad();
    CHECK(sg_query_image_pixelformat(offscreen->image()->gpu->image) == SG_PIXELFORMAT_R8);
    Surface* surface;
    CHECK(offscreen->GetSurfaceLevel(0, &surface) == S_OK);
    CHECK(device.ColorFill(surface, nullptr, 0x7f000000) == S_OK);
    surface->Release();
    offscreen->Release();
    CHECK(device.CreateTexture(8, 8, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                               D3DPOOL_DEFAULT, &offscreen, nullptr) == S_OK);
    CHECK(device.UpdateTexture(image, offscreen) == S_OK);
    offscreen->PreLoad();
    CHECK(offscreen->GetSurfaceLevel(0, &surface) == S_OK);
    CHECK(device.ColorFill(surface, nullptr, 0xff00ff00) == S_OK);
    surface->Release();
    offscreen->Release();

    constexpr float quad[4][3]{{-1,-1,0},{1,-1,0},{1,1,0},{-1,1,0}};
    Buffer* buffer;
    CHECK(device.CreateVertexBuffer(sizeof(quad), 0, D3DFVF_XYZ, D3DPOOL_DEFAULT, &buffer, nullptr) == S_OK);
    void* memory;
    CHECK(buffer->Lock(0, 0, &memory, 0) == S_OK);
    std::memcpy(memory, quad, sizeof(quad));
    buffer->Unlock();
    device.SetStreamSource(0, buffer, 0, sizeof(quad[0]));
    device.SetFVF(D3DFVF_XYZ);
    device.SetTexture(0, image);
    buffer->Release();
    image->Release();

    // Deliberately exceed a tiny uniform arena. Retain the same static mesh
    // and image over device recreation, invalidating all old Sokol names.
    for (int generation = 1; generation <= 2; ++generation) {
        if (generation == 2) {
            sg_shutdown();
            CHECK(!hardware());
            setup();
            CHECK(!hardware());
            rejects<std::runtime_error>([&] { beginFrame(target); });
            // Loading may continue before the host returns new attachments.
            device.Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1, 0);
            device.DrawPrimitive(D3DPT_TRIANGLEFAN, 0, 2);
            endFrame();
            CHECK(!sg_query_stats().total.images.allocated);
            target.generation = host.generation;
        }
        CHECK(beginFrame(target) == (generation == 2));
        device.Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0, 1, 0);
        rejects<std::runtime_error>([&] { device.DrawPrimitive(D3DPT_TRIANGLEFAN, 1, 2); });
        auto before = host.frame;
        for (int i = 0; i < 32; ++i) {
            CHECK(device.DrawPrimitive(D3DPT_TRIANGLEFAN, 0, 2) == S_OK);
            CHECK(device.DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0])) == S_OK);
        }
        endFrame();
        CHECK(host.frame > before);
        CHECK(frame().state.vertices->gpu->generation == target.generation);
        CHECK(frame().state.textures[0]->gpu->generation == target.generation);
        host.commit();
    }
    shutdown();
    const auto stats = sg_query_stats().total;
    CHECK(stats.images.allocated == stats.images.deallocated);
    CHECK(stats.views.allocated == stats.views.deallocated);
    CHECK(stats.buffers.allocated == stats.buffers.deallocated);
    CHECK(stats.samplers.allocated == stats.samplers.deallocated);
    CHECK(stats.shaders.allocated == stats.shaders.deallocated);
    CHECK(stats.pipelines.allocated == stats.pipelines.deallocated);
    sg_shutdown();

    // A failed load can end before beginFrame. Teardown must leave resources
    // whose numeric names have already been reused by the new device intact.
    setup();
    target.generation = host.generation;
    initialize(64, 64, &target);
    device.Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1, 0);
    sg_shutdown();
    setup();
    sg_image_desc desc{};
    desc.width = desc.height = 1;
    desc.usage.color_attachment = true;
    auto replacement = sg_make_image(desc);
    shutdown();
    CHECK(sg_query_image_state(replacement) == SG_RESOURCESTATE_VALID);
    sg_shutdown();
    CHECK(errors == 0);
}
} // namespace

int main() {
    try {
        pixels();
        blockCompression();
        materials();
        render();
        return 0;
    } catch (const std::exception& e) {
        shutdown();
        if (sg_isvalid()) sg_shutdown();
        std::cerr << "Renderer test failed: " << e.what() << '\n';
        return 1;
    }
}
