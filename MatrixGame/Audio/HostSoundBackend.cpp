#include "HostSoundBackend.hpp"
#include <MatrixPlatform/Text.hpp>
#include <stdexcept>

namespace Matrix::Audio {
HostSoundBackend::HostSoundBackend(const SMGDRangersInterface& callbacks) : callbacks_(callbacks) {
    if (!callbacks_.m_SoundCreate || !callbacks_.m_SoundDestroy || !callbacks_.m_SoundPlay ||
        !callbacks_.m_SoundIsPlay || !callbacks_.m_SoundVolume || !callbacks_.m_SoundPan)
        throw std::invalid_argument("Incomplete host sound callbacks");
}
SoundHandle HostSoundBackend::create(std::wstring_view path, int group, bool loop) {
    if (path.find(L'\0') != std::wstring_view::npos) throw std::invalid_argument("Embedded null in host sound path");
    const auto units = Text::toUtf16(path);
    // The historical callback accepts mutable text. Lend a private, terminated
    // copy so an accidental host write cannot mutate a configuration string.
    std::basic_string<RobotChar> text(units.begin(), units.end());
    return callbacks_.m_SoundCreate(text.data(), group, loop ? 1 : 0);
}
void HostSoundBackend::destroy(SoundHandle sound) noexcept { if (sound) callbacks_.m_SoundDestroy(sound); }
bool HostSoundBackend::play(SoundHandle sound) noexcept {
    if (!sound) return false;
    callbacks_.m_SoundPlay(sound);
    return true;
}
bool HostSoundBackend::playing(SoundHandle sound) noexcept { return sound && callbacks_.m_SoundIsPlay(sound) != 0; }
void HostSoundBackend::volume(SoundHandle sound, float value) noexcept { if (sound) callbacks_.m_SoundVolume(sound, value); }
void HostSoundBackend::pan(SoundHandle sound, float value) noexcept { if (sound) callbacks_.m_SoundPan(sound, value); }
}
