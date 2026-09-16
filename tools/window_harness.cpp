#include <MatrixWindow/Window.hpp>
#include "RobotConfiguration.hpp"
#include "FormEvents.hpp"
#include "FrameClock.hpp"
#include "CFile.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <chrono>
#include <iostream>

namespace {
class HarnessForm final : public CForm {
    Matrix::Windowing::Window& window_;
public:
    bool running = true, active = true;
    explicit HarnessForm(Matrix::Windowing::Window& window) : window_(window) {}
    void Enter() override { window_.textInput(true); }
    void Leave() override { window_.textInput(false); }
    void Draw() override {} // This harness has no renderer.
    void Takt(int) override {}
    void MouseMove(int, int) override {}
    void MouseKey(ButtonStatus status, int key, int x, int y) override {
        std::cout << "Mouse " << key << " status " << status << " at pixel " << x << ',' << y << std::endl;
    }
    void Keyboard(bool down, uint8_t key) override {
        std::cout << "Key " << int(key) << (down ? " down" : " up") << std::endl;
        if (key == Matrix::Input::Escape && down) running = false;
    }
    void SystemEvent(ESysEvent event) override {
        active = event == SYSEV_ACTIVATED;
        std::cout << (active ? "Focus gained" : "Focus lost; held input cleared") << std::endl;
    }
};
}

int main(int argc, char** argv) {
    using namespace Matrix::Windowing;
    try {
        bool smoke = false;
        for (int i = 1; i < argc; ++i) {
            if (std::string_view(argv[i]) == "--smoke") smoke = true;
            else if (std::string_view(argv[i]) == "--game-root" && i + 1 < argc) {
                Base::CFile::SetDataRoot(Matrix::Text::fromUtf8(argv[++i]));
                Base::CFile::AddPackFile(L"DATA\\robots.pkg"); Base::CFile::OpenPackFiles();
                RobotConfiguration config(L"Rus"); Base::CBlockPar data, interface;
                config.restoreData(data); config.restoreInterface(interface);
                std::cout << "Loaded game configuration: " << data.BlockCount() << " data blocks, " << interface.BlockCount() << " interface blocks\n";
            } else throw std::invalid_argument("Usage: MatrixWindowHarness [--smoke] [--game-root DIRECTORY]");
        }
        Window window(Options{"Matrix — window and input harness", 960, 640});
        HarnessForm form(window);
        Matrix::Runtime::FormEvents formEvents;
        Matrix::Runtime::FrameClock frameClock;
        FormChange(&form);
        const auto describe = [&] {
            const auto size = window.metrics();
            const auto title = "Matrix — " + std::to_string(size.width) + "x" + std::to_string(size.height) +
                " points / " + std::to_string(size.pixelWidth) + "x" + std::to_string(size.pixelHeight) + " pixels";
            window.setTitle(title); std::cout << title << std::endl;
        };
        describe();
        const auto started = std::chrono::steady_clock::now();
        while (form.running) {
            SDL_Event raw;
            if (SDL_WaitEventTimeout(&raw, 16)) {
                if (raw.type == SDL_EVENT_QUIT) form.running = false;
                if (auto event = window.translate(raw)) {
                    if (!formEvents.dispatch(form, *event, window.metrics())) {
                        if (std::holds_alternative<CloseEvent>(*event)) form.running = false;
                        else if (std::holds_alternative<ResizeEvent>(*event)) describe();
                        else if (const auto* text = std::get_if<TextEvent>(&*event)) {
                            window.setTitle("Matrix — text: " + text->utf8);
                            std::cout << "Text: " << text->utf8 << std::endl;
                        }
                    }
                }
            }
            form.Takt(frameClock.step(Matrix::Runtime::FrameClock::Clock::now(), form.active));
            if (smoke && std::chrono::steady_clock::now() - started > std::chrono::milliseconds(500)) form.running = false;
        }
        FormChange(nullptr);
        Base::CFile::ReleasePackFiles();
    } catch (const Base::CException& e) {
        std::cerr << Matrix::Text::toUtf8(e.Info()) << '\n'; return 1;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n'; return 1;
    }
}
