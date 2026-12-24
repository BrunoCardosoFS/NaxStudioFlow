add_library(naxflow_test_support OBJECT
    ${PROJECT_SOURCE_DIR}/src/core/models.h
    ${PROJECT_SOURCE_DIR}/src/core/audio/WaveformExtractor.cpp
    ${PROJECT_SOURCE_DIR}/src/core/audio/WaveformExtractor.h
    ${PROJECT_SOURCE_DIR}/src/core/config/AppConfig.h
    ${PROJECT_SOURCE_DIR}/src/core/config/ConfigRepository.cpp
    ${PROJECT_SOURCE_DIR}/src/core/config/ConfigRepository.h
    ${PROJECT_SOURCE_DIR}/src/core/cartwall/CartItem.h
    ${PROJECT_SOURCE_DIR}/src/core/cartwall/CartWallTableModel.cpp
    ${PROJECT_SOURCE_DIR}/src/core/cartwall/CartWallTableModel.h
    ${PROJECT_SOURCE_DIR}/src/core/catalog/CatalogItem.h
    ${PROJECT_SOURCE_DIR}/src/core/catalog/CatalogListModel.cpp
    ${PROJECT_SOURCE_DIR}/src/core/catalog/CatalogListModel.h
    ${PROJECT_SOURCE_DIR}/src/core/catalog/CatalogRepository.cpp
    ${PROJECT_SOURCE_DIR}/src/core/catalog/CatalogRepository.h
    ${PROJECT_SOURCE_DIR}/src/core/catalog/CatalogScanner.cpp
    ${PROJECT_SOURCE_DIR}/src/core/catalog/CatalogScanner.h
    ${PROJECT_SOURCE_DIR}/src/core/catalog/FolderItem.h
    ${PROJECT_SOURCE_DIR}/src/core/catalog/FolderListModel.cpp
    ${PROJECT_SOURCE_DIR}/src/core/catalog/FolderListModel.h
    ${PROJECT_SOURCE_DIR}/src/core/playlist/MediaDurationProber.cpp
    ${PROJECT_SOURCE_DIR}/src/core/playlist/MediaDurationProber.h
    ${PROJECT_SOURCE_DIR}/src/core/playlist/PlaylistBlockSync.cpp
    ${PROJECT_SOURCE_DIR}/src/core/playlist/PlaylistBlockSync.h
    ${PROJECT_SOURCE_DIR}/src/core/playlist/PlaylistListModel.cpp
    ${PROJECT_SOURCE_DIR}/src/core/playlist/PlaylistListModel.h
    ${PROJECT_SOURCE_DIR}/src/core/playlist/PlaylistManager.cpp
    ${PROJECT_SOURCE_DIR}/src/core/playlist/PlaylistManager.h
    ${PROJECT_SOURCE_DIR}/src/core/playlist/player/PlayerManager.cpp
    ${PROJECT_SOURCE_DIR}/src/core/playlist/player/PlayerManager.h
    ${PROJECT_SOURCE_DIR}/src/core/storage/AppPaths.cpp
    ${PROJECT_SOURCE_DIR}/src/core/storage/AppPaths.h
    ${PROJECT_SOURCE_DIR}/src/core/storage/BlockModels.h
    ${PROJECT_SOURCE_DIR}/src/core/storage/BlockRepository.cpp
    ${PROJECT_SOURCE_DIR}/src/core/storage/BlockRepository.h
    ${PROJECT_SOURCE_DIR}/src/core/storage/BlockStorageWorker.cpp
    ${PROJECT_SOURCE_DIR}/src/core/storage/BlockStorageWorker.h
    ${PROJECT_SOURCE_DIR}/src/core/storage/BlockTemplateLoader.cpp
    ${PROJECT_SOURCE_DIR}/src/core/storage/BlockTemplateLoader.h
    ${PROJECT_SOURCE_DIR}/src/core/storage/DataBootstrap.cpp
    ${PROJECT_SOURCE_DIR}/src/core/storage/DataBootstrap.h
    ${PROJECT_SOURCE_DIR}/src/core/storage/MediaPathResolver.cpp
    ${PROJECT_SOURCE_DIR}/src/core/storage/MediaPathResolver.h
    ${PROJECT_SOURCE_DIR}/src/core/utils/TimeUtils.cpp
    ${PROJECT_SOURCE_DIR}/src/core/utils/TimeUtils.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/cartwall/CartWallView.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/cartwall/CartWallView.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/catalog/CatalogItemDelegate.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/catalog/CatalogItemDelegate.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/catalog/CatalogWidget.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/catalog/CatalogWidget.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/catalog/CatalogWidget.ui
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/catalog/FolderItemDelegate.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/catalog/FolderItemDelegate.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/common/DialogStyles.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/editor/MixEditor.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/editor/MixEditor.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/editor/MixEditor.ui
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/editor/WaveformWidget.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/editor/WaveformWidget.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/playlist/OpenScheduleDialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/playlist/OpenScheduleDialog.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/playlist/PlaylistItemDelegate.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/playlist/PlaylistItemDelegate.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/playlist/PlaylistView.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/playlist/PlaylistView.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/settings/AudioSettingsPage.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/settings/AudioSettingsPage.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/settings/CatalogSettingsPage.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/settings/CatalogSettingsPage.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/settings/GeneralSettingsPage.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/settings/GeneralSettingsPage.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/settings/PlaylistSettingsPage.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/settings/PlaylistSettingsPage.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/settings/SettingsDialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/settings/SettingsDialog.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/settings/SettingsUiHelpers.h
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/settings/TodoSettingsPages.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/widgets/settings/TodoSettingsPages.h
    ${PROJECT_SOURCE_DIR}/src/resources/app.qrc
)

target_include_directories(naxflow_test_support PUBLIC
    ${PROJECT_SOURCE_DIR}/src
)

target_link_libraries(naxflow_test_support PUBLIC
    Qt6::Core
    Qt6::Multimedia
    Qt6::Sql
    Qt6::Widgets
)

function(add_flow_unit_test target_name test_name source_file)
    qt_add_executable(${target_name} ${source_file})
    target_link_libraries(${target_name} PRIVATE
        naxflow_test_support
        Qt6::Test
    )
    add_test(NAME ${test_name} COMMAND ${target_name})
endfunction()

add_flow_unit_test(test_playlist_manager PlaylistManagerTests test_playlist_manager.cpp)
add_flow_unit_test(test_mix_editor MixEditorTests test_mix_editor.cpp)
add_flow_unit_test(test_commands CommandsTests test_commands.cpp)
add_flow_unit_test(test_storage_and_mirrors StorageAndMirrorsTests test_storage_and_mirrors.cpp)
add_flow_unit_test(test_block_storage BlockStorageTests test_block_storage.cpp)
add_flow_unit_test(test_settings_and_config SettingsAndConfigTests test_settings_and_config.cpp)
add_flow_unit_test(test_dynamic_playlist DynamicPlaylistTests test_dynamic_playlist.cpp)
