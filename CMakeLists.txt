cmake_minimum_required(VERSION 3.27)
project(MeshTrust LANGUAGES CXX)

option(MESHTRUST_BUILD_TESTS "Build MeshTrust tests" ON)

add_executable(MeshTrust
    main.cpp
    MeshTrustCore.h
    PCG.h
    LinkTrust.h
)

target_compile_features(MeshTrust PRIVATE cxx_std_23)

if(MSVC)
    target_compile_options(MeshTrust PRIVATE /permissive- /W4)
else()
    target_compile_options(MeshTrust PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(MESHTRUST_BUILD_TESTS)
    enable_testing()
    find_package(Catch2 CONFIG REQUIRED)

    add_executable(MeshTrustTests
        tests/MeshTrustTests.cpp
        MeshTrustCore.h
        PCG.h
        LinkTrust.h
    )

    target_compile_features(MeshTrustTests PRIVATE cxx_std_23)
    target_link_libraries(MeshTrustTests PRIVATE Catch2::Catch2WithMain)

    if(MSVC)
        target_compile_options(MeshTrustTests PRIVATE /permissive- /W4)
    else()
        target_compile_options(MeshTrustTests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    include(CTest)
    include(Catch)
    catch_discover_tests(MeshTrustTests)
endif()
