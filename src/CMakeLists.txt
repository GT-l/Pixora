# Pixora core library + application executable.
# 所有业务逻辑位于 C++ 核心库；QML 仅负责展示与交互。

set(PIXORA_CORE_SOURCES
    Core/PixoraTypes.cpp
    Core/Error.cpp

    DataStorage/Database.cpp
    DataStorage/PhotoRepository.cpp
    DataStorage/ReviewRepository.cpp
    DataStorage/OperationRepository.cpp

    FileSystem/FileScanner.cpp
    FileSystem/FileOperations.cpp
    FileSystem/FolderTreeModel.cpp

    ImageEngine/ImageCache.cpp
    ImageEngine/ExifReader.cpp
    ImageEngine/ImageDecodeTask.cpp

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
    target_link_libraries(pixora_core PUBLIC shell32 ole32)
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
)

if(APPLE)
    set_target_properties(Pixora PROPERTIES
        MACOSX_BUNDLE_ICON_FILE AppIcon)
    # 打包阶段由 CI 注入 iconset；源码树中缺省图标为可选资源
endif()

install(TARGETS Pixora
    BUNDLE DESTINATION .
    RUNTIME DESTINATION bin)
