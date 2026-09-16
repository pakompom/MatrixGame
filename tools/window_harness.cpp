#include <MatrixWindow/Window.hpp>
#include "RobotConfiguration.hpp"
#include "CFile.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <chrono>
#include <iostream>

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
        window.textInput(true);
        const auto describe = [&] {
            const auto size = window.metrics();
            const auto title = "Matrix — " + std::to_string(size.width) + "x" + std::to_string(size.height) +
                " points / " + std::to_string(size.pixelWidth) + "x" + std::to_string(size.pixelHeight) + " pixels";
            window.setTitle(title); std::cout << title << std::endl;
        };
        describe();
        const auto started = std::chrono::steady_clock::now();
        bool running = true;
        while (running) {
            SDL_Event raw;
            if (SDL_WaitEventTimeout(&raw, 16)) {
                if (raw.type == SDL_EVENT_QUIT) running = false;
                if (auto event = window.translate(raw)) {
                    if (std::holds_alternative<CloseEvent>(*event)) running = false;
                    else if (std::holds_alternative<ResizeEvent>(*event)) describe();
                    else if (const auto* focus = std::get_if<FocusEvent>(&*event))
                        std::cout << (focus->focused ? "Focus gained" : "Focus lost; held input cleared") << std::endl;
                    else if (const auto* key = std::get_if<KeyEvent>(&*event)) {
                        std::cout << "Key " << int(key->key) << (key->down ? " down" : " up") << std::endl;
                        if (key->key == Matrix::Input::Escape && key->down) running = false;
                    } else if (const auto* text = std::get_if<TextEvent>(&*event)) {
                        window.setTitle("Matrix — text: " + text->utf8);
                        std::cout << "Text: " << text->utf8 << std::endl;
                    }
                }
            }
            if (smoke && std::chrono::steady_clock::now() - started > std::chrono::milliseconds(500)) running = false;
        }
        Base::CFile::ReleasePackFiles();
    } catch (const Base::CException& e) {
        std::cerr << Matrix::Text::toUtf8(e.Info()) << '\n'; return 1;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n'; return 1;
    }
}
