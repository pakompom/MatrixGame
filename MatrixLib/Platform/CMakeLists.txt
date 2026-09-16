add_library(MatrixPlatform STATIC src/Text.cpp src/File.cpp)
target_include_directories(MatrixPlatform PUBLIC include)
target_link_libraries(MatrixPlatform PUBLIC MatrixBuildOptions)
