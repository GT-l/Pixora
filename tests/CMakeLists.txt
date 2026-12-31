# 单元测试：同一套业务测试在 macOS 与 Windows 上运行。
qt_wrap_cpp(PIXORA_TEST_MOC TestClasses.h)

add_executable(pixora-tests
    ${PIXORA_TEST_MOC}
    main.cpp
    tst_database.cpp
    tst_reviewengine.cpp
    tst_filesystem.cpp
    tst_imagecache.cpp
    tst_photomanager.cpp
    tst_organizer.cpp
    tst_updatechecker.cpp
    tst_selfupdater.cpp
    tst_pairprocessing.cpp
    tst_rawmetadata.cpp
    tst_exifreader.cpp
    tst_colorprofile.cpp
)

target_link_libraries(pixora-tests PRIVATE pixora_core Qt6::Test)
add_test(NAME pixora-tests COMMAND pixora-tests)
set_tests_properties(pixora-tests PROPERTIES TIMEOUT 180)

# 输出 JUnit XML，便于 CI 在 artifact 名中标注 T/F/E/S
# Qt Test 原生 -o 输出 XML：由 workflow 调用时传入

# 手动运行的性能实验，避免在 CI 中使用依赖机器速度的断言。
add_executable(pixora-bench EXCLUDE_FROM_ALL benchmark.cpp)
target_link_libraries(pixora-bench PRIVATE pixora_core)

# 手工压力测试，使用独立临时图库与配置。
qt_add_resources(WORKFLOW_QRC "${CMAKE_CURRENT_SOURCE_DIR}/../pixora.qrc")
add_executable(pixora-workflow EXCLUDE_FROM_ALL workflow.cpp ${WORKFLOW_QRC})
target_link_libraries(pixora-workflow PRIVATE pixora_core Qt6::Test)
