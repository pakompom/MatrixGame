add_executable(MatrixTextTest text_test.cpp)
target_include_directories(MatrixTextTest PRIVATE ${PROJECT_SOURCE_DIR}/MatrixLib/Base)
target_link_libraries(MatrixTextTest PRIVATE MatrixPlatform)
add_test(NAME text COMMAND MatrixTextTest)
