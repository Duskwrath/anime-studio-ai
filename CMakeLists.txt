cmake_minimum_required(VERSION 3.21)
project(AnimeStudioAI VERSION 0.2.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets Multimedia MultimediaWidgets Sql Concurrent)
qt_standard_project_setup(REQUIRES 6.8)
qt_add_executable(anime-studio
    src/app/main.cpp
    src/domain/project.h src/domain/project.cpp
    src/services/tools.h src/services/tools.cpp
    src/services/jobs.h src/services/jobs.cpp
    src/services/pcmrecorder.h src/services/pcmrecorder.cpp
    src/rendering/compositor.h src/rendering/compositor.cpp
    src/ui/timeline.h src/ui/timeline.cpp
    src/ui/mainwindow.h src/ui/mainwindow.cpp
    src/ui/widgets/studioicons.h src/ui/widgets/cuestrip.h
    src/ui/pages/pagehelpers.h
    src/ui/pages/pageutilities.cpp
    src/ui/pages/projectpages.cpp
    src/ui/pages/generationpage.cpp
    src/ui/pages/audiopages.cpp
    src/ui/pages/systempages.cpp
    src/ui/pages/exportpage.cpp
    src/ui/pages/pageupdates.cpp
)
target_include_directories(anime-studio PRIVATE src)
target_link_libraries(anime-studio PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Multimedia Qt6::MultimediaWidgets Qt6::Sql Qt6::Concurrent
)
qt_add_resources(anime-studio "studio_resources" PREFIX "/" FILES
    resources/theme.qss resources/model-manifest.json resources/icons/down.png resources/icons/up.png resources/icons/check.png workers/model_download.py
)
install(TARGETS anime-studio RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/linux/anime-studio-ai.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/linux/anime-studio-ai.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
set(CPACK_PACKAGE_NAME "anime-studio-ai")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_GENERATOR "TGZ")
include(CPack)
include(CTest)
if(BUILD_TESTING)
    target_sources(anime-studio PRIVATE tests/screen_smoke.cpp tests/screen_smoke.h)
    target_compile_definitions(anime-studio PRIVATE STUDIO_UI_SMOKE)
    add_test(NAME studio-ui COMMAND anime-studio --ui-smoke)
    set_tests_properties(studio-ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 45)
    add_subdirectory(tests)
endif()
