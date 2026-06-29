cmake_minimum_required(VERSION 3.20)
project(AnchorExample)

add_definitions(-D_WIN32_WINNT=0x0601)
include_directories(. .. ../src ../src/third_party ../src/third_party/spdlog/include ../src/third_party/boost)

add_executable(anchor_example anchor_example.cc)
target_link_libraries(anchor_example Anchor_static)

add_executable(anchor_example_shared anchor_example.cc)
target_link_libraries(anchor_example_shared Anchor_shared)

add_executable(context_example context_example.cc)
target_link_libraries(context_example Anchor_static)

add_executable(reporter_example reporter_example.cc)
target_link_libraries(reporter_example Anchor_static)
