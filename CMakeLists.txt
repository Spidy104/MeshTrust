cmake_minimum_required(VERSION 4.1)
project(MeshTrust)

set(CMAKE_CXX_STANDARD 23)

add_executable(MeshTrust main.cpp
        MeshTrustCore.h
        PCG.h
        LinkTrust.h)

target_link_libraries(MeshTrust PRIVATE stdc++exp)
