find_package(SDL3 3.2 CONFIG REQUIRED)
add_library(MatrixWindow STATIC src/Window.cpp src/Keys.cpp)
target_include_directories(MatrixWindow PUBLIC include)
target_link_libraries(MatrixWindow PUBLIC MatrixPlatform SDL3::SDL3)
