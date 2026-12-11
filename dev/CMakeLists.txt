cmake_minimum_required(VERSION 3.16)
project(PlutoSDR CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

option(SDR_GUI "Собрать графическую панель PlutoSDR" ON)

find_package(SoapySDR REQUIRED)

add_executable(main
    main.cpp
    radio.cpp
    dsp.cpp
)

target_compile_features(main PRIVATE cxx_std_17)
target_link_libraries(main PRIVATE ${SoapySDR_LIBRARIES})

if(SDR_GUI)
    find_package(glfw3 REQUIRED)
    find_package(OpenGL REQUIRED)
    find_package(Threads REQUIRED)

    include(FetchContent)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()

    # ImGui v1.89.9
    FetchContent_Declare(imgui
        URL https://codeload.github.com/ocornut/imgui/tar.gz/c6e0284ac58b3f205c95365478888f7b53b077e2
        URL_HASH SHA256=a417dd7f069937df8f75b2609817de66282562f9ef25e0e1176a66cfec2fc74b
    )
    # ImPlot v0.16
    FetchContent_Declare(implot
        URL https://codeload.github.com/epezent/implot/tar.gz/18c72431f8265e2b0b5378a3a73d8a883b2175ff
        URL_HASH SHA256=4787c77e6050f3bdc19f39eecf87d5b321bd3096321142b63f8169e1aa8f9b34
    )
    FetchContent_MakeAvailable(imgui implot)

    target_sources(main PRIVATE
        gui.cpp
        monitor.cpp
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
        ${implot_SOURCE_DIR}/implot.cpp
        ${implot_SOURCE_DIR}/implot_items.cpp
    )
    target_include_directories(main PRIVATE
        "${imgui_SOURCE_DIR}"
        "${imgui_SOURCE_DIR}/backends"
        "${implot_SOURCE_DIR}"
    )
    target_compile_definitions(main PRIVATE SDR_GUI)
    target_link_libraries(main PRIVATE glfw OpenGL::GL Threads::Threads ${CMAKE_DL_LIBS})
endif()
