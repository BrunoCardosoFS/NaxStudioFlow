target_sources(${EXECUTABLE_NAME} PRIVATE
    models.h

    audio/WaveformExtractor.cpp
    audio/WaveformExtractor.h

    config/AppConfig.h
    config/ConfigRepository.cpp
    config/ConfigRepository.h

    catalog/CatalogItem.h
    catalog/CatalogListModel.cpp
    catalog/CatalogListModel.h
    catalog/CatalogRepository.cpp
    catalog/CatalogRepository.h
    catalog/CatalogScanner.cpp
    catalog/CatalogScanner.h
    catalog/FolderItem.h
    catalog/FolderListModel.cpp
    catalog/FolderListModel.h

    cartwall/CartItem.h
    cartwall/CartWallTableModel.cpp
    cartwall/CartWallTableModel.h

    playlist/MediaDurationProber.cpp
    playlist/MediaDurationProber.h
    playlist/PlaylistManager.cpp
    playlist/PlaylistManager.h
    playlist/PlaylistListModel.cpp
    playlist/PlaylistListModel.h
    playlist/PlaylistBlockSync.cpp
    playlist/PlaylistBlockSync.h
    playlist/player/PlayerManager.cpp
    playlist/player/PlayerManager.h

    storage/AppPaths.cpp
    storage/AppPaths.h
    storage/BlockModels.h
    storage/BlockRepository.cpp
    storage/BlockRepository.h
    storage/BlockStorageWorker.cpp
    storage/BlockStorageWorker.h
    storage/BlockTemplateLoader.cpp
    storage/BlockTemplateLoader.h
    storage/DataBootstrap.cpp
    storage/DataBootstrap.h
    storage/MediaPathResolver.cpp
    storage/MediaPathResolver.h

    utils/TimeUtils.cpp
    utils/TimeUtils.h
)

target_include_directories(${EXECUTABLE_NAME}
    PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)