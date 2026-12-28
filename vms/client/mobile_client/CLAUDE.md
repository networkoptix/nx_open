# CLAUDE.md

// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

## C++ backend

### QML type -> C++ class

All headers relative to `src/`.

| QML type | C++ header | What it does |
| --- | --- | --- |
| CameraButtonController | `nx/vms/client/mobile/camera/buttons/camera_button_controller.h` | Soft triggers, audio, PTZ, I/O buttons |
| CameraButtonsModel | `nx/vms/client/mobile/camera/buttons/camera_buttons_model.h` | List model for action buttons |
| PtzController | `nx/mobile_client/controllers/resource_ptz_controller.h` | Pan-tilt-zoom control |
| PtzPresetModel | `nx/mobile_client/models/ptz_preset_model.h` | PTZ preset list |
| AudioController | `nx/mobile_client/controllers/audio_controller.h` | Two-way audio per camera |
| SessionManager | `nx/vms/client/mobile/session/session_manager.h` | Server connection sessions |
| OrganizationSessionManager | `nx/vms/client/mobile/session/organization_session_manager.h` | Organization mode: log in / log out, owns the `OrganizationSession` of a log in |
| OrganizationStructureWatcher | `nx/vms/client/mobile/session/organization_structure_watcher.h` | Folders of the organization and the folder path of each site, polled from the Cloud; owned by `OrganizationSession` (`organizationSessionManager.structureWatcher`) |
| MediaDownloadBackend | `nx/vms/client/mobile/camera/media_download_backend.h` | Video export/download |
| ShareBookmarkBackend | `nx/vms/client/mobile/camera/share_bookmark_backend.h` | Bookmark sharing |
| PushNotificationProvider | `nx/vms/client/mobile/push_notification/push_notification_provider.h` | Push notification data |
| PushNotificationManager | `nx/vms/client/mobile/push_notification/push_notification_manager.h` | Push notification subscriptions |
| ObjectsLoader | `nx/vms/client/mobile/timeline/objects_loader.h` | Timeline objects (events, bookmarks, analytics) |
| OrganizationTreeModel | `nx/vms/client/mobile/models/organization_tree_model.h` | Organization resource tree: folders, sites, their resources |
| ResourceTreeModel | `nx/vms/client/mobile/models/resource_tree_model.h` | Resource tree (cameras, devices) |
| BaseResourceTreeModel | `nx/vms/client/mobile/models/base_resource_tree_model.h` | Base of the resource tree models, the type of `ResourceTreeItem.treeModel` |
| TreeViewModelAdapter | `nx/vms/client/mobile/models/tree_view_model_adapter.h` | Model of `TreeView` in `ResourceTreeItem`: reports layout changes of several parents (moves between parents) as full ones, which QML TreeView mishandles |
| QnCameraListModel | `models/camera_list_model.h` | Camera list with filtering |
| VoiceSpectrumItem | `nx/client/mobile/two_way_audio/voice_spectrum_item.h` | Audio spectrum viz |

Core types (not mobile-specific, under `open/vms/client/nx_vms_client_core/`): MediaPlayer and
ChunkProvider in the QML module `nx.vms.client.core`, ResourceHelper in `Nx.Core`.

### Legacy code (older namespaces)

- `src/nx/mobile_client/controllers/` -- PtzController, AudioController
- `src/nx/client/mobile/motion/` -- motion masks, chunk watchers
- `src/nx/client/mobile/two_way_audio/` -- voice spectrum visualization

## UI Map

All paths relative to `static-resources/qml/Nx/`. Private subcomponents under `Screens/private/<ScreenName>/`.

### App shell

- Layout mode (horizontal compact / compact / medium / expanded / unsupported, by window size) -> `Ui/LayoutController.qml`, `Ui/LayoutMode.qml`
- Screen container -> `Ui/UiContainer.qml`
- Base screen with left/right panels, splash -> `Items/AdaptiveScreen.qml`
- Too-small window notice (Unsupported layout mode hides the screens, they keep the last supported layout and interrupt the video) -> `Ui/UiContainer.qml`
- Side panel -> `Items/Panel.qml`
- Top bar -> `Controls/ToolBar.qml`
- Bottom navigation -> `Mobile/Ui/ScreenNavigationBar.qml`
- Snackbar -> `Controls/SnackBar.qml`

### Sessions Screen -- `Screens/SessionsScreen.qml`

Also known as: Home Screen, Welcome Screen, Sites Tab, Server List

- Site list -> `Items/SiteList.qml`
- Organization tree (tablet) -> `private/SessionsScreen/OrganizationTreeView.qml`
- Connect to server -> `Screens/CustomConnectionScreen.qml`
- Cloud login -> `Screens/Cloud/Login.qml`

### Organization Screen -- `Screens/OrganizationScreen.qml`

Also known as: Org Mode, Organization View

View screen of the organization mode (`windowContext.organizationSessionManager`), opened by logging in
to an organization from the Sessions Screen. Derived from the Resources Screen: it differs by the
tree in the Resources panel and has no Site session. Screen switching and the access loss banner ->
`Ui/UiController.qml`.

- Resources panel (splash on phone, left panel on tablet) -> `Mobile/Ui/ResourceTreeItem.qml` with
  `OrganizationTreeModel`, tree built by
  `src/nx/vms/client/mobile/resource_views/entity_resource_tree/organization_tree_entity_builder.h`

### Resources Screen -- `Screens/ResourcesScreen.qml`

Also known as: Camera Grid, Devices Grid, Camera List

- Cameras grid -> `private/ResourcesScreen/CamerasGrid.qml`
- Camera tile -> `private/ResourcesScreen/CameraItem.qml`
- Resource tree -> `Mobile/Ui/ResourceTreeItem.qml`

### Video Screen -- `Screens/VideoScreen.qml`

Also known as: Camera Screen, Live View, Video View

- Video player -> `private/VideoScreen/ScalableVideo.qml`
- Controller -> `private/VideoScreen/VideoScreenController.qml`
- Timeline -> `private/VideoScreen/DataTimeline.qml`
- PTZ panel -> `private/VideoScreen/PtzPanel.qml`, `private/VideoScreen/Ptz/Joystick.qml`
- Action buttons (soft triggers, two-way audio) -> `private/VideoScreen/ActionSheet.qml`
- Export -> `Mobile/Ui/Sheets/DownloadMediaDurationSheet.qml`

### Feed Screen -- `Screens/FeedScreen.qml`

Also known as: Notifications Screen, Notifications Tab

- Feed with its filters (module `Nx.Screens.Feed`, shown by the Sessions Screen too) -> `Screens/Feed/Feed.qml`
- Notification list -> `Screens/Feed/FeedView.qml`
- Pages of the filters (Sites, Status) -> `Screens/Feed/FeedFilters.qml`
- Notification item -> `Screens/Feed/Notification.qml`
- Feed state -> `Ui/FeedStateProvider.qml`

### Event Search Screen -- `Screens/EventSearch/EventSearchScreen.qml`

Also known as: Bookmark List, Object Search, Smart Search

- Search results -> `Screens/EventSearch/private/items/EventSearchItem.qml`
- Filters -> `Screens/EventSearch/private/items/FiltersItem.qml`
- Sharing -> `Mobile/Ui/Sheets/ShareBookmarkSheet.qml`

### Menu Screen -- `Screens/MenuScreen.qml`

Also known as: Side Menu, Burger Menu

### Settings Screen -- `Screens/SettingsScreen.qml`

Subpages under `private/SettingsScreen/`: InterfaceSettingsPage, PerformanceSettingsPage, SecuritySettingsPage, PushExpertModePage, BetaFeaturesPage, DeveloperSettingsPage, AppInfoPage.

### Non-obvious shared controls

- Sheet (bottom/right) -> `Mobile/Controls/AdaptiveSheet.qml`
- Spinner -> `Controls/CircleBusyIndicator.qml`
- Skeleton loader -> `Items/Skeleton.qml`, its shapes -> `Items/MaskItem.qml`
- Popup -> `Mobile/Popups/PopupBase.qml`, `Mobile/Popups/StandardPopup.qml`

### Dialogs

- SSL certificate -> `Web/UnknownSslCertificateDialog.qml`, `Web/InvalidOrChangedCertificateDialog.qml`
- External link -> `Web/LinkAboutToOpenDialog.qml`
- 2FA error -> `Web/TwoFactorAuthenticationErrorDialog.qml`

## Tests

- C++ unit tests (GoogleTest): `unit_tests/`, target `mobile_client_ut`. Fixture with the
  application context in the unit tests mode:
  `unit_tests/src/nx/vms/client/mobile/test_support/test_context.h`.
- QML tests (Qt Quick Test): `unit_tests/qml/`, target `mobile_client_qml_ut`. Test files are
  `unit_tests/qml/static-resources/tests/<module path>/tst_*.qml`. See `unit_tests/qml/readme.md`
  for the conventions, the available environment and how to run them.
