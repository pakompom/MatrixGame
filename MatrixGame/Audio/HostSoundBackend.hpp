#pragma once
#include "SoundBackend.hpp"
#include "MatrixGameDll.hpp"

namespace Matrix::Audio {
// Copies the callback addresses; never depends on a mutable global interface
// pointer. The host/module providing these functions must outlive this adapter.
class HostSoundBackend final : public SoundBackend {
    SMGDRangersInterface callbacks_;
public:
    explicit HostSoundBackend(const SMGDRangersInterface& callbacks);
    SoundHandle create(std::wstring_view path, int group, bool loop) override;
    void destroy(SoundHandle sound) noexcept override;
    bool play(SoundHandle sound) noexcept override;
    bool playing(SoundHandle sound) noexcept override;
    void volume(SoundHandle sound, float value) noexcept override;
    void pan(SoundHandle sound, float value) noexcept override;
};
}
