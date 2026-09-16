#include "Pack.hpp"
#include <iostream>

int main(int argc, char** argv) {
    try {
        if (argc < 2 || argc > 3 || (argc == 3 && std::string_view(argv[2]) != "--verify")) {
            std::cerr << "Usage: MatrixInspectAssets PACKAGE [--verify]\n";
            return 2;
        }
        const bool verify = argc == 3;
        Matrix::Assets::Package package(Matrix::IO::pathFromUtf8(argv[1]));
        std::uint64_t total = 0;
        std::size_t compressed = 0;
        for (const auto& entry : package.entries()) {
            total += entry.size;
            compressed += entry.compressed;
            if (verify) package.read(entry.path);
        }
        std::cout << package.entries().size() << " files, " << compressed << " compressed, "
                  << total << " decoded bytes" << (verify ? "; all assets decoded successfully" : "") << '\n';
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
