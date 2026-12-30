cmake_minimum_required(VERSION 3.16)
project(kiddos-ui VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)
pkg_check_modules(SDL2 REQUIRED sdl2)
pkg_check_modules(SDL2_IMAGE REQUIRED SDL2_image)
pkg_check_modules(SDL2_TTF REQUIRED SDL2_ttf)

set(KIDDOS_SOURCES
    main.cpp
    security/PinWorkflow.cpp
    security/pin_store.cpp
    app/Application.cpp
    app/CatalogRefreshController.cpp
    app/MusicBrowserController.cpp
    app/MusicPlaybackController.cpp
    app/NavigationController.cpp
    app/ParentCenter.cpp
    app/PinScreenController.cpp
    ui/ArtworkGrid.cpp
    ui/SharedHeader.cpp
    ui/UI.cpp
    screens/GameLibraryScreen.cpp
    screens/HomeScreen.cpp
    screens/MovieScreens.cpp
    screens/MusicScreens.cpp
    screens/TVShowScreens.cpp
    screens/SystemScreens.cpp
    screens/ParentScreen.cpp
    screens/WifiScreen.cpp
    services/GameCatalog.cpp
    services/CatalogLoader.cpp
    services/LibraryData.cpp
    services/MovieCatalog.cpp
    services/MovieLauncher.cpp
    services/MediaPlaybackWorkflow.cpp
    services/MusicWorkflow.cpp
    services/MusicCatalog.cpp
    services/MusicPlaylistConfig.cpp
    services/StoryProgressStore.cpp
    services/MusicArtworkResolver.cpp
    services/MusicMetadataReader.cpp
    services/TVShowCatalog.cpp
    services/VideoPlaybackOverlay.cpp
    services/MusicLauncher.cpp
    services/TVShowLauncher.cpp
    services/GameLauncher.cpp
    services/GameProgressStore.cpp
    services/GameVisualStyleStore.cpp
    services/GameDisplayProfileStore.cpp
    services/MediaDisplayProfileStore.cpp
    services/GameplayViewportResolver.cpp
    services/GameLaunchProfile.cpp
    services/BatteryService.cpp
    services/DeviceInfoService.cpp
    services/WifiService.cpp
    services/PowerService.cpp
)

add_executable(kiddos-ui ${KIDDOS_SOURCES})
target_compile_definitions(kiddos-ui PRIVATE KIDDOS_VERSION="${PROJECT_VERSION}")

target_include_directories(kiddos-ui PRIVATE
    ${SDL2_INCLUDE_DIRS}
    ${SDL2_IMAGE_INCLUDE_DIRS}
    ${SDL2_TTF_INCLUDE_DIRS}
)
target_link_directories(kiddos-ui PRIVATE
    ${SDL2_LIBRARY_DIRS}
    ${SDL2_IMAGE_LIBRARY_DIRS}
    ${SDL2_TTF_LIBRARY_DIRS}
)
target_link_libraries(kiddos-ui PRIVATE
    ${SDL2_LIBRARIES}
    ${SDL2_IMAGE_LIBRARIES}
    ${SDL2_TTF_LIBRARIES}
    Threads::Threads
)
target_compile_options(kiddos-ui PRIVATE
    ${SDL2_CFLAGS_OTHER}
    ${SDL2_IMAGE_CFLAGS_OTHER}
    ${SDL2_TTF_CFLAGS_OTHER}
)

install(TARGETS kiddos-ui RUNTIME DESTINATION bin)
