#include <MatrixPlatform/Text.hpp>

#include <stdexcept>

namespace Matrix::Text {
namespace {
[[noreturn]] void invalid() { throw std::invalid_argument("Invalid Unicode text"); }
void scalar(std::uint32_t c) {
    if (c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff)) invalid();
}
template <class String> void append(String& out, std::uint32_t c) {
    scalar(c);
    using Char = typename String::value_type;
    if constexpr (sizeof(Char) == 2) {
        if (c > 0xffff) {
            c -= 0x10000;
            out.push_back(static_cast<Char>(0xd800 + (c >> 10)));
            out.push_back(static_cast<Char>(0xdc00 + (c & 1023)));
            return;
        }
    }
    out.push_back(static_cast<Char>(c));
}
template <class View, class F> void each(View text, F emit) {
    for (std::size_t i = 0; i < text.size(); ++i) {
        auto c = static_cast<std::uint32_t>(text[i]);
        if constexpr (sizeof(typename View::value_type) == 2) {
            if (c >= 0xd800 && c <= 0xdbff) {
                if (++i == text.size()) invalid();
                auto low = static_cast<std::uint32_t>(text[i]);
                if (low < 0xdc00 || low > 0xdfff) invalid();
                c = 0x10000 + ((c - 0xd800) << 10) + low - 0xdc00;
            }
        }
        scalar(c);
        emit(c);
    }
}
}

std::wstring fromUtf8(std::string_view text) {
    std::wstring out;
    for (std::size_t i = 0; i < text.size();) {
        auto c = static_cast<std::uint8_t>(text[i++]);
        if (c < 0x80) { append(out, c); continue; }
        unsigned count;
        std::uint32_t value, minimum;
        if (c >= 0xc2 && c <= 0xdf) { count = 1; value = c & 31; minimum = 0x80; }
        else if (c >= 0xe0 && c <= 0xef) { count = 2; value = c & 15; minimum = 0x800; }
        else if (c >= 0xf0 && c <= 0xf4) { count = 3; value = c & 7; minimum = 0x10000; }
        else invalid();
        if (count > text.size() - i) invalid();
        while (count--) {
            auto next = static_cast<std::uint8_t>(text[i++]);
            if ((next & 0xc0) != 0x80) invalid();
            value = (value << 6) | (next & 63);
        }
        if (value < minimum) invalid();
        append(out, value);
    }
    return out;
}

std::string toUtf8(std::wstring_view text) {
    std::string out;
    each(text, [&](std::uint32_t c) {
        if (c < 0x80) out.push_back(static_cast<char>(c));
        else {
            if (c < 0x800) out.push_back(static_cast<char>(0xc0 | (c >> 6)));
            else {
                if (c < 0x10000) out.push_back(static_cast<char>(0xe0 | (c >> 12)));
                else {
                    out.push_back(static_cast<char>(0xf0 | (c >> 18)));
                    out.push_back(static_cast<char>(0x80 | ((c >> 12) & 63)));
                }
                out.push_back(static_cast<char>(0x80 | ((c >> 6) & 63)));
            }
            out.push_back(static_cast<char>(0x80 | (c & 63)));
        }
    });
    return out;
}

std::wstring fromUtf16(std::u16string_view text) {
    std::wstring out;
    each(text, [&](std::uint32_t c) { append(out, c); });
    return out;
}
std::u16string toUtf16(std::wstring_view text) {
    std::u16string out;
    each(text, [&](std::uint32_t c) { append(out, c); });
    return out;
}
std::wstring fromUtf16Le(std::span<const std::uint8_t> bytes) {
    if (bytes.size() % 2) invalid();
    std::u16string units;
    units.reserve(bytes.size() / 2);
    for (std::size_t i = 0; i < bytes.size(); i += 2)
        units.push_back(static_cast<char16_t>(bytes[i] | (std::uint16_t(bytes[i + 1]) << 8)));
    return fromUtf16(units);
}
std::string asciiLower(std::string_view text) {
    std::string out(text);
    for (char& c : out) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return out;
}
}
