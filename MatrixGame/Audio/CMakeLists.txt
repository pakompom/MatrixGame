add_library(MatrixAudio STATIC HostSoundBackend.cpp VoicePool.cpp)
target_include_directories(MatrixAudio PUBLIC . ../src)
target_link_libraries(MatrixAudio PUBLIC MatrixBase)
