cmake_minimum_required(VERSION 3.16)
project(MyTM CXX C)
if(APPLE)
    enable_language(OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O2 -Wall")

# 公共源：引擎核心 + 渲染层 + 模组/存档/音效/联机
set(CORE_SOURCES
    src/core/noise.cpp
    src/core/chunk.cpp
    src/core/world.cpp
    src/core/mesher.cpp
    src/core/player.cpp
    src/core/skin.cpp
    src/core/raycast.cpp
    src/core/mob.cpp
    src/core/save.cpp
    src/core/account.cpp
    src/core/structure.cpp
    src/net/lan.cpp
    src/mod/mod.cpp
    src/audio/audio.cpp
    src/render/renderer.cpp
    src/render/ui.cpp
    src/render/texture.cpp)

if(ANDROID)
    # ---------- Android（GLES3，NativeActivity，与桌面一致的共享核心 mobile_game） ----------
    add_definitions(-DMYTM_GLES)
    add_library(mytm SHARED
        src/platform/android_main.cpp
        src/platform/mobile_game.cpp
        third_party/android_native_app_glue/android_native_app_glue.c
        ${CORE_SOURCES})
    target_include_directories(mytm PRIVATE src third_party third_party/android_native_app_glue)
    target_link_libraries(mytm log EGL GLESv3 android OpenSLES)
elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # ---------- iOS（GLES3，UIKit，与桌面一致的共享核心 mobile_game） ----------
    add_definitions(-DMYTM_GLES)
    set(ASSET_CAT "${CMAKE_CURRENT_SOURCE_DIR}/ios/Assets.xcassets")
    # iOS 直接编译原版桌面 src/main.cpp（8 项主菜单与全部功能原样保留），
    # 仅通过 ios_glfw_shim / ios_desktop_main / ios_desktop_platform 提供平台适配层
    file(GLOB IOS_SKINS "${CMAKE_CURRENT_SOURCE_DIR}/assets/skins/*.png")
    file(GLOB IOS_EXAMPLES "${CMAKE_CURRENT_SOURCE_DIR}/examples/*")
    add_executable(mytm MACOSX_BUNDLE
        src/main.cpp
        src/platform/ios_desktop_main.mm
        src/platform/ios_glfw_shim.mm
        src/platform/ios_desktop_platform.mm
        ${ASSET_CAT}
        ${IOS_SKINS}
        ${IOS_EXAMPLES}
        ${CORE_SOURCES})
    set_source_files_properties(src/main.cpp PROPERTIES COMPILE_FLAGS "-Dmain=mytm_desktop_main")
    set_source_files_properties(src/platform/ios_desktop_main.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    set_source_files_properties(src/platform/ios_glfw_shim.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    set_source_files_properties(src/platform/ios_desktop_platform.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    set_source_files_properties(${ASSET_CAT} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    foreach(f ${IOS_SKINS})
        set_source_files_properties(${f} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/assets/skins")
    endforeach()
    foreach(f ${IOS_EXAMPLES})
        set_source_files_properties(${f} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/examples")
    endforeach()
    target_include_directories(mytm PRIVATE src third_party)
    set_target_properties(mytm PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist"
        MACOSX_BUNDLE_BUNDLE_NAME "MyTM"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.moustache.mytm"
        MACOSX_BUNDLE_BUNDLE_VERSION "8"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "0.7.1"
        XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME "AppIcon"
        XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "com.moustache.mytm"
        XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
        XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "13.0"
        XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO"
        XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO"
        XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY ""
        XCODE_ATTRIBUTE_ENABLE_BITCODE "NO")
    target_link_libraries(mytm PRIVATE "-framework UIKit" "-framework QuartzCore"
                                     "-framework OpenGLES" "-framework AudioToolbox"
                                     "-framework AuthenticationServices" "-framework Foundation"
                                     "-framework CoreGraphics"
                                     "-weak_framework UniformTypeIdentifiers")
else()
    # ---------- Windows / macOS / Linux（GLFW + OpenGL 3.3 core） ----------
    find_package(OpenGL REQUIRED)
    find_package(glfw3 QUIET)
    find_package(Threads REQUIRED)
    find_package(ALSA QUIET)
    # desktop 同时编译 mobile_game.cpp，保证移动端共享核心在每次桌面构建中都被编译检查
    set(DESKTOP_SOURCES src/main.cpp src/platform/mobile_game.cpp src/platform/desktop_platform.cpp ${CORE_SOURCES})
    if(WIN32)
        list(APPEND DESKTOP_SOURCES src/platform/win_resources.rc)
    endif()
    if(APPLE)
        list(APPEND DESKTOP_SOURCES src/platform/AppIcon.icns)
        file(GLOB MAC_SKINS "${CMAKE_CURRENT_SOURCE_DIR}/assets/skins/*.png")
        file(GLOB MAC_EXAMPLES "${CMAKE_CURRENT_SOURCE_DIR}/examples/*")
        list(APPEND DESKTOP_SOURCES ${MAC_SKINS} ${MAC_EXAMPLES})
    endif()
    add_executable(mytm MACOSX_BUNDLE ${DESKTOP_SOURCES})
    if(WIN32)
        set_target_properties(mytm PROPERTIES WIN32_EXECUTABLE TRUE)
    endif()
    if(APPLE)
        set_source_files_properties(src/platform/AppIcon.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
        foreach(f ${MAC_SKINS})
            set_source_files_properties(${f} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/assets/skins")
        endforeach()
        foreach(f ${MAC_EXAMPLES})
            set_source_files_properties(${f} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/examples")
        endforeach()
        set_target_properties(mytm PROPERTIES
            MACOSX_BUNDLE_ICON_FILE "AppIcon.icns"
            MACOSX_BUNDLE_BUNDLE_NAME "MyTM"
            MACOSX_BUNDLE_GUI_IDENTIFIER "com.moustache.mytm"
            MACOSX_BUNDLE_BUNDLE_VERSION "8"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "0.7.1")
    endif()
    target_include_directories(mytm PRIVATE src third_party)
    if(TARGET glfw)
        target_link_libraries(mytm PRIVATE glfw OpenGL::GL Threads::Threads)
    else()
        target_link_libraries(mytm PRIVATE glfw ${OpenGL_LIBRARIES} Threads::Threads)
    endif()
    if(ALSA_FOUND)
        target_compile_definitions(mytm PRIVATE MYTM_HAS_ALSA)
        target_include_directories(mytm PRIVATE ${ALSA_INCLUDE_DIRS})
        target_link_libraries(mytm PRIVATE ${ALSA_LIBRARIES})
    endif()
    if(WIN32)
        target_link_libraries(mytm PRIVATE ws2_32 shell32 winmm comdlg32)
    else()
        target_link_libraries(mytm PRIVATE dl)
    endif()

    set(TEST_SOURCES ${CORE_SOURCES})
    list(REMOVE_ITEM TEST_SOURCES src/render/renderer.cpp src/render/ui.cpp)
    add_executable(mytm_tests tests/test_core.cpp ${TEST_SOURCES})
    target_include_directories(mytm_tests PRIVATE src third_party)
    target_link_libraries(mytm_tests PRIVATE Threads::Threads)
    if(WIN32)
        target_link_libraries(mytm_tests PRIVATE ws2_32 winmm)
    endif()
    if(ALSA_FOUND)
        target_compile_definitions(mytm_tests PRIVATE MYTM_HAS_ALSA)
        target_include_directories(mytm_tests PRIVATE ${ALSA_INCLUDE_DIRS})
        target_link_libraries(mytm_tests PRIVATE ${ALSA_LIBRARIES})
    endif()
endif()
