// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
#include "Backend.hpp"
#include <cstring>

namespace Matrix::Render {
namespace {
// Only minimaps and portraits need readback. Projected shadows are
// generated and sampled on the GPU, including after device recreation.
bool colorAttachment(D3DFORMAT format) {
    return format == D3DFMT_A8 || format == D3DFMT_X8R8G8B8 || format == D3DFMT_A8R8G8B8;
}

std::shared_ptr<Image> makeImage(unsigned width, unsigned height, unsigned levels, DWORD usage,
                                 D3DFORMAT format, D3DPOOL pool) {
    auto result = std::make_shared<Image>();
    auto& p = result->pixels;
    p.width = width;
    p.height = height;
    p.format = format;
    p.levels = mipCount(width, height, levels);
    result->pool = pool;
    result->usage = usage;
    if (!result->target() && !result->depth()) p.bytes.resize(p.offset(p.levels));
    return result;
}

HRESULT describe(const Image& image, UINT level, D3DSURFACE_DESC* desc) {
    const auto& p = image.pixels;
    if (!desc || level >= p.levels) return E_FAIL;
    *desc = {p.format, image.pool, p.levelWidth(level), p.levelHeight(level), D3DMULTISAMPLE_NONE, 0, image.usage};
    return S_OK;
}
} // namespace

ResidentImage::~ResidentImage() {
    if (generation != Render::generation() || !hardware()) return;
    if (attachment.id) sg_destroy_view(attachment);
    if (texture.id) sg_destroy_view(texture);
    if (image.id) sg_destroy_image(image);
}

void Image::restorePixels() {
    if (pixels.bytes.empty() && !encoded.empty()) pixels = decode(encoded, pixels.levels, pixels.blocks);
}

void Image::ensureResident() {
    if (!hardware() || host || (gpu && gpu->generation == generation())) return;
    auto resident = std::make_shared<ResidentImage>();
    resident->generation = generation();
    sg_image_desc desc{};
    desc.width = int(pixels.width);
    desc.height = int(pixels.height);
    desc.num_mipmaps = int(pixels.levels);
    desc.sample_count = 1;
    desc.pixel_format = colorFormat();
    Bytes converted;
    if (depth()) {
        desc.pixel_format = SG_PIXELFORMAT_DEPTH_STENCIL;
        desc.usage.depth_stencil_attachment = true;
    } else if (target()) {
        desc.usage.color_attachment = true;
        desc.usage.copy_src = !mask();
    } else {
        restorePixels();
        const auto bc = pixels.blocks;
        if (mask()) {
            desc.data = {pixels.bytes.data(), pixels.bytes.size()};
        } else if (bc != SG_PIXELFORMAT_NONE && sg_query_pixelformat(bc).sample &&
                   !(pixels.width % 4) && !(pixels.height % 4)) {
            desc.pixel_format = bc;
            desc.data = {pixels.bytes.data(), pixels.bytes.size()};
        } else {
            if (bc == SG_PIXELFORMAT_NONE) {
                converted = pixels.rgba(false);
            } else {
                auto decoded = pixels;
                decoded.decompress();
                converted = decoded.rgba(false);
            }
            desc.data = {converted.data(), converted.size()};
        }
    }
    desc.label = depth() ? "Matrix depth" : target() ? "Matrix render image" : "Matrix texture";
    resident->image = sg_make_image(desc);
    if (sg_query_image_state(resident->image) != SG_RESOURCESTATE_VALID)
        throw std::runtime_error("Cannot allocate Matrix image");
    if (!depth()) {
        sg_view_desc sampler{};
        sampler.texture.image = resident->image;
        resident->texture = sg_make_view(sampler);
        if (sg_query_view_state(resident->texture) != SG_RESOURCESTATE_VALID)
            throw std::runtime_error("Cannot allocate Matrix texture view");
    }
    if (depth() || target()) {
        sg_view_desc output{};
        if (depth()) output.depth_stencil_attachment.image = resident->image;
        else output.color_attachment.image = resident->image;
        resident->attachment = sg_make_view(output);
        if (sg_query_view_state(resident->attachment) != SG_RESOURCESTATE_VALID)
            throw std::runtime_error("Cannot allocate Matrix target view");
    }
    gpu = std::move(resident);
    if (!encoded.empty()) Bytes{}.swap(pixels.bytes);
    if (target() && !pixels.bytes.empty()) uploadTarget(*this);
}

void Image::syncToCpu() {
    if (depth() || (target() && mask())) throw std::logic_error("Cannot read a GPU-only attachment as color");
    if (!target()) {
        // A CPU lock (or a surface copy) may change any mip level. Keep
        // these pixels authoritative from now on, including after a reset.
        restorePixels();
        Bytes{}.swap(encoded);
        pixels.decompress();
        return;
    }
    flush();
    if (!modified && !pixels.bytes.empty()) return;
    if (hardware() && sg_query_backend() != SG_BACKEND_DUMMY) {
        ensureResident();
        pixels.bytes.resize(pixels.offset(1));
        const auto read = frame().host.read_rgba;
        Bytes rgba(size_t(pixels.width) * pixels.height * 4);
        if (!read || !gpu || !read(gpu->image, rgba.data(), int(pixels.width), int(pixels.height)))
            throw std::runtime_error("Matrix offscreen texture readback failed");
        auto* out = pixels.bytes.data();
        for (size_t i = 0; i < rgba.size(); i += 4) {
            *out++ = rgba[i + 2];
            *out++ = rgba[i + 1];
            *out++ = rgba[i];
            *out++ = pixels.format == D3DFMT_X8R8G8B8 ? 255 : rgba[i + 3];
        }
    } else {
        pixels.bytes.resize(pixels.offset(1));
    }
    modified = false;
}

HRESULT Image::lock(UINT level, D3DLOCKED_RECT* lock, const RECT* area, DWORD flags) {
    if (!lock || depth() || (target() && mask()) || level >= pixels.levels || host) return E_FAIL;
    const int w = int(pixels.levelWidth(level)), h = int(pixels.levelHeight(level));
    const RECT rect = area ? *area : RECT{0,0,w,h};
    if (rect.left < 0 || rect.top < 0 || rect.right > w || rect.bottom > h ||
        rect.left >= rect.right || rect.top >= rect.bottom)
        throw std::runtime_error("Invalid Matrix texture lock rectangle");
    syncToCpu();
    lock->Pitch = w * int(pixels.pixelSize());
    lock->pBits = pixels.bytes.data() + pixels.offset(level) + rect.top * lock->Pitch + rect.left * pixels.pixelSize();
    lockedForWrite = !(flags & D3DLOCK_READONLY);
    return S_OK;
}

HRESULT Image::unlock(UINT level) {
    if (level >= pixels.levels) return E_FAIL;
    if (lockedForWrite) {
        gpu.reset();
        lockedForWrite = false;
    }
    return S_OK;
}

Texture::Texture(std::shared_ptr<Image> image) : image_(std::move(image)) {}
Texture::~Texture() = default;
UINT Texture::GetLevelCount() const { return image_->pixels.levels; }
HRESULT Texture::GetLevelDesc(UINT level, D3DSURFACE_DESC* desc) const { return describe(*image_, level, desc); }
HRESULT Texture::GetSurfaceLevel(UINT level, Surface** out) {
    if (!out || level >= GetLevelCount()) return E_FAIL;
    *out = new Surface(image_, level);
    return S_OK;
}
HRESULT Texture::LockRect(UINT level, D3DLOCKED_RECT* lock, const RECT* area, DWORD flags) {
    return image_->lock(level, lock, area, flags);
}
HRESULT Texture::UnlockRect(UINT level) { return image_->unlock(level); }
HRESULT Texture::AddDirtyRect(const RECT*) {
    image_->gpu.reset();
    return S_OK;
}
void Texture::PreLoad() { image_->ensureResident(); }

Surface::Surface(std::shared_ptr<Image> image, UINT level) : image_(std::move(image)), level_(level) {}
HRESULT Surface::GetDesc(D3DSURFACE_DESC* desc) const { return describe(*image_, level_, desc); }
HRESULT Surface::LockRect(D3DLOCKED_RECT* lock, const RECT* area, DWORD flags) {
    return image_->lock(level_, lock, area, flags);
}
HRESULT Surface::UnlockRect() { return image_->unlock(level_); }

HRESULT Device::CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format,
                              D3DPOOL pool, Texture** out, void*) {
    if (!out || !width || !height || format == D3DFMT_UNKNOWN || format == D3DFMT_D24S8) return E_FAIL;
    if ((usage & D3DUSAGE_RENDERTARGET) && (levels != 1 || !colorAttachment(format))) return E_FAIL;
    *out = new Texture(makeImage(width, height, levels, usage, format, pool));
    return S_OK;
}
HRESULT Device::CreateRenderTarget(UINT w, UINT h, D3DFORMAT format, DWORD, DWORD, BOOL, Surface** out, void*) {
    if (!out || !w || !h || !colorAttachment(format)) return E_FAIL;
    *out = new Surface(makeImage(w, h, 1, D3DUSAGE_RENDERTARGET, format, D3DPOOL_DEFAULT), 0);
    return S_OK;
}
HRESULT Device::CreateDepthStencilSurface(UINT w, UINT h, D3DFORMAT, DWORD, DWORD, BOOL, Surface** out, void*) {
    if (!out || !w || !h) return E_FAIL;
    *out = new Surface(makeImage(w, h, 1, 0, D3DFMT_D24S8, D3DPOOL_DEFAULT), 0);
    return S_OK;
}

HRESULT Device::UpdateTexture(Texture* from, Texture* to) {
    if (!from || !to) return E_FAIL;
    const auto& src = from->image();
    const auto& dst = to->image();
    if (src->pixels.width != dst->pixels.width || src->pixels.height != dst->pixels.height ||
        src->pixels.format != dst->pixels.format || src->pixels.levels != dst->pixels.levels) return E_FAIL;
    if (src->target() || dst->target()) src->syncToCpu();
    dst->pixels = src->pixels;
    dst->encoded = src->encoded;
    dst->gpu.reset();
    dst->modified = false;
    return S_OK;
}
HRESULT Device::GetRenderTargetData(Surface* from, Surface* to) {
    return D3DXLoadSurfaceFromSurface(to, nullptr, nullptr, from, nullptr, nullptr, D3DX_FILTER_NONE, 0);
}
} // namespace Matrix::Render

HRESULT D3DXLoadSurfaceFromSurface(IDirect3DSurface9* to, void*, const RECT* dst, IDirect3DSurface9* from, void*,
                                   const RECT* src, DWORD, D3DCOLOR) {
    if (!from || !to || dst || src) return E_FAIL;
    auto& in = *from->image();
    auto& out = *to->image();
    in.syncToCpu();
    if (!out.target()) out.syncToCpu();
    if (in.pixels.levelSize(from->level()) != out.pixels.levelSize(to->level())) return E_FAIL;
    out.pixels.bytes.resize(out.pixels.offset(out.pixels.levels));
    std::memmove(out.pixels.bytes.data() + out.pixels.offset(to->level()),
                 in.pixels.bytes.data() + in.pixels.offset(from->level()), in.pixels.levelSize(from->level()));
    out.gpu.reset();
    out.modified = false;
    return S_OK;
}

HRESULT D3DXCreateTextureFromFileInMemoryEx(IDirect3DDevice9*, const void* source, UINT bytes, UINT width, UINT height,
                                           UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, DWORD, DWORD,
                                           D3DCOLOR key, void*, void*, IDirect3DTexture9** texture) {
    if (!texture || !source || !bytes || width || height || key || (usage & D3DUSAGE_RENDERTARGET)) return E_FAIL;
    auto result = std::make_shared<Matrix::Render::Image>();
    result->usage = usage;
    result->pool = pool;
    const std::span file{static_cast<const std::uint8_t*>(source), bytes};
    // Generate BC1 for the requested opaque terrain sheets or retain BC2
    // for DDS files with missing mipmaps. Other backends keep full color.
    auto generated = format == D3DFMT_DXT1 ? SG_PIXELFORMAT_BC1_RGBA : SG_PIXELFORMAT_BC2_RGBA;
    if (!Matrix::Render::hardware() || !sg_query_pixelformat(generated).sample) generated = SG_PIXELFORMAT_NONE;
    result->pixels = Matrix::Render::decode(file, levels, generated);
    if (file.size() < result->pixels.bytes.size()) result->encoded.assign(file.begin(), file.end());
    *texture = new IDirect3DTexture9(std::move(result));
    return S_OK;
}
