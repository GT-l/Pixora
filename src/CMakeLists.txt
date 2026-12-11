# Pixora core library + application executable.
# 所有业务逻辑位于 C++ 核心库；QML 仅负责展示与交互。

set(PIXORA_CORE_SOURCES
    Core/PixoraTypes.cpp
    Core/Error.cpp

    DataStorage/Database.cpp
    DataStorage/XmpMetadata.cpp
    DataStorage/MetadataStore.cpp
    DataStorage/PhotoRepository.cpp
    DataStorage/ReviewRepository.cpp
    DataStorage/OperationRepository.cpp

    FileSystem/FileScanner.cpp
    FileSystem/FileOperations.cpp
    FileSystem/FolderTreeModel.cpp

    ImageEngine/ImageCache.cpp
    ImageEngine/ColorProfile.cpp
    ImageEngine/ExifReader.cpp
    ImageEngine/ImageDecodeTask.cpp
    ImageEngine/SystemIconProvider.cpp
    ImageEngine/RawMetadata.cpp

    ReviewEngine/ReviewEngine.cpp

    PhotoManager/PhotoLibrary.cpp
    PhotoManager/FilterModel.cpp

    Organization/Organizer.cpp

    PlatformAdapter/PlatformAdapter.cpp
    PlatformAdapter/MacPlatformAdapter.cpp
    PlatformAdapter/WindowsPlatformAdapter.cpp

    Application/AppController.cpp
    Application/UpdateChecker.cpp
)

# 系统标题栏外观适配（按平台选择实现）
if(APPLE)
    enable_language(OBJCXX)
    list(APPEND PIXORA_CORE_SOURCES PlatformAdapter/SystemAppearance_mac.mm)
    list(APPEND PIXORA_CORE_SOURCES ImageEngine/SystemIconProvider_mac.mm)
elseif(WIN32)
    list(APPEND PIXORA_CORE_SOURCES PlatformAdapter/SystemAppearance_win.cpp)
endif()

add_library(pixora_core STATIC ${PIXORA_CORE_SOURCES})

target_include_directories(pixora_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/Core
    ${CMAKE_CURRENT_SOURCE_DIR}/DataStorage
    ${CMAKE_CURRENT_SOURCE_DIR}/FileSystem
    ${CMAKE_CURRENT_SOURCE_DIR}/ImageEngine
    ${CMAKE_CURRENT_SOURCE_DIR}/ReviewEngine
    ${CMAKE_CURRENT_SOURCE_DIR}/PhotoManager
    ${CMAKE_CURRENT_SOURCE_DIR}/Organization
    ${CMAKE_CURRENT_SOURCE_DIR}/PlatformAdapter
    ${CMAKE_CURRENT_SOURCE_DIR}/Application
)

target_compile_definitions(pixora_core PUBLIC
    PIXORA_VERSION_STRING="${PROJECT_VERSION}")

target_link_libraries(pixora_core PUBLIC
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Sql Qt6::Concurrent Qt6::Network)

if(PIXORA_HAVE_SVG)
    target_link_libraries(pixora_core PUBLIC Qt6::Svg)
endif()

if(APPLE)
    target_compile_definitions(pixora_core PUBLIC PIXORA_PLATFORM_MACOS)
elseif(WIN32)
    target_compile_definitions(pixora_core PUBLIC PIXORA_PLATFORM_WINDOWS)
    target_link_libraries(pixora_core PUBLIC shell32 ole32 dwmapi)
endif()

# -----------------------------------------------------------------------------
# qrc 必须在资源文件所在作用域调用，否则生成规则缺失
qt_add_resources(PIXORA_QRC "${CMAKE_CURRENT_SOURCE_DIR}/../pixora.qrc")

qt_add_executable(Pixora
    main.cpp
    ${PIXORA_QRC}
)

target_link_libraries(Pixora PRIVATE pixora_core)
if(PIXORA_HAVE_QUICKCONTROLS2)
    target_link_libraries(Pixora PRIVATE Qt6::QuickControls2)
endif()

set_target_properties(Pixora PROPERTIES
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE_GUI_IDENTIFIER com.pixora.photomanager
    MACOSX_BUNDLE_BUNDLE_NAME "Pixora"
    MACOSX_BUNDLE_DISPLAY_NAME "Pixora"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_COPYRIGHT "© 2026 Pixora"
)

if(WIN32)
    # 嵌入 .ico 与版本信息：否则 exe / 任务栏 / 快捷方式显示默认空白图标。
    # .rc 由模板在配置阶段生成 —— 版本号不再手写，杜绝「发版后 exe 属性仍是旧版本」。
    file(TO_CMAKE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../resources/windows/AppIcon.ico" PIXORA_ICON_PATH)
    if(PROJECT_VERSION MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)")
        set(PIXORA_RC_VERSION "${CMAKE_MATCH_1},${CMAKE_MATCH_2},${CMAKE_MATCH_3},0")
    else()
        set(PIXORA_RC_VERSION "0,0,0,0")
    endif()
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/../resources/windows/pixora.rc.in"
        "${CMAKE_CURRENT_BINARY_DIR}/pixora.rc"
        @ONLY)
    target_sources(Pixora PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/pixora.rc")
endif()

if(APPLE)
    # 自定义 Info.plist：声明 TCC 用途说明、最小系统版本与摄影分类，
    # 避免 macOS 在每次访问「桌面 / 文稿 / 下载」时弹出无说明的权限请求。
    set_target_properties(Pixora PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/../resources/Info.plist.in")
endif()

if(APPLE)
    # 真实 .icns 图标随 app 包一起打包，Finder / Dock 即可显示 Pixora 图标
    set(PIXORA_BUNDLE_ICON "${CMAKE_CURRENT_SOURCE_DIR}/../resources/AppIcon.icns")
    set_source_files_properties(${PIXORA_BUNDLE_ICON} PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources")
    target_sources(Pixora PRIVATE ${PIXORA_BUNDLE_ICON})
    set_target_properties(Pixora PROPERTIES
        MACOSX_BUNDLE_ICON_FILE AppIcon.icns)
endif()

install(TARGETS Pixora
    BUNDLE DESTINATION .
    RUNTIME DESTINATION bin)
