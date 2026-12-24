target_sources(${EXECUTABLE_NAME} PRIVATE
    catalog/CatalogItemDelegate.cpp
    catalog/CatalogItemDelegate.h
    catalog/FolderItemDelegate.cpp
    catalog/FolderItemDelegate.h
    catalog/CatalogWidget.cpp
    catalog/CatalogWidget.h
    catalog/CatalogWidget.ui

    common/DialogStyles.h

    playlist/OpenScheduleDialog.h
    playlist/OpenScheduleDialog.cpp
    playlist/PlaylistItemDelegate.h
    playlist/PlaylistItemDelegate.cpp
    playlist/PlaylistView.h
    playlist/PlaylistView.cpp

    cartwall/CartWallView.cpp
    cartwall/CartWallView.h
    cartwall/CartWallItemDelegate.cpp
    cartwall/CartWallItemDelegate.h

    editor/MixEditor.cpp
    editor/MixEditor.h
    editor/MixEditor.ui
    editor/WaveformWidget.cpp
    editor/WaveformWidget.h

    settings/AudioSettingsPage.cpp
    settings/AudioSettingsPage.h
    settings/CatalogSettingsPage.cpp
    settings/CatalogSettingsPage.h
    settings/GeneralSettingsPage.cpp
    settings/GeneralSettingsPage.h
    settings/PlaylistSettingsPage.cpp
    settings/PlaylistSettingsPage.h
    settings/SettingsDialog.cpp
    settings/SettingsDialog.h
    settings/SettingsUiHelpers.h
    settings/TodoSettingsPages.cpp
    settings/TodoSettingsPages.h
)

target_include_directories(${EXECUTABLE_NAME}
    PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)