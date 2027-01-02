// SPDX-FileCopyrightText: Copyright 2025-2026 shadLauncher4 Project
// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <iostream>
#include <QDesktopServices>
#include <QTimeZone>
#include <QtWidgets>
#include <SDL3/SDL.h>
#include "background_music_player.h"
#include "common/assert.h"
#include "common/path_util.h"
#include "core/emulator_settings.h"
#include "core/emulator_state.h"
#include "core/user_settings.h"
#include "game_info.h"
#include "gui_application.h"
#include "gui_settings.h"
#include "log_classes_dialog.h"
#include "log_presets_dialog.h"
#ifdef ENABLE_UPDATER
#include "qt_ui/check_update.h"
#endif
#include <iostream>
#include "settings_dialog.h"
#include "settings_dialog_helper_texts.h"
#include "ui_settings_dialog.h"
#include "vulkan_devices.h"

// Normalize paths consistently for equality checks
static inline std::string NormalizePath(const std::filesystem::path& p) {
    // Convert to a normalized lexical path
    auto np = p.lexically_normal();

    // Convert to UTF-8 string
    auto u8 = np.generic_u8string();
    std::string s(u8.begin(), u8.end());

#ifdef _WIN32
    // Windows paths: drive letters are case-insensitive to normalize case
    // Example: "C:/Games" vs "c:/Games"
    if (s.size() >= 2 && s[1] == ':')
        s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
#endif

    return s;
}

// Equality operators
inline bool operator==(GameInstallDir const& a, GameInstallDir const& b) {
    return a.enabled == b.enabled && NormalizePath(a.path) == NormalizePath(b.path);
}

inline bool operator!=(GameInstallDir const& a, GameInstallDir const& b) {
    return !(a == b);
}

void LogUpdateLevels() {
    spdlog::level default_log_level = spdlog::level::info;
    std::unordered_map<std::string, spdlog::level> log_level_per_class;

    if (EmulatorSettings.IsLogEnable()) {
        for (const auto class_level : std::views::split(EmulatorSettings.GetLogFilter(), ' ')) {
            const auto class_level_pair =
                std::views::split(class_level, ':') | std::ranges::to<std::vector<std::string>>();

            if (class_level_pair.size() != 2) {
                std::cerr << "bad log filter provided" << std::endl;
                continue;
            }

            if (class_level_pair.front()[0] == '*') {
                default_log_level = spdlog::level_from_str(class_level_pair.back() |
                                                           std::ranges::to<std::string>());
            } else {
                log_level_per_class[class_level_pair.front() | std::ranges::to<std::string>()] =
                    spdlog::level_from_str(class_level_pair.back() |
                                           std::ranges::to<std::string>());
            }
        }
    }

    for (auto& [name, logger] : Common::Log::ALL_LOGGERS) {
        ASSERT_MSG(logger != nullptr, "logger {} is null", name);

        if (EmulatorSettings.IsLogEnable()) {
            const auto level_it = log_level_per_class.find(std::string(name));

            logger->set_level(level_it != log_level_per_class.end() ? level_it->second
                                                                    : default_log_level);
        } else {
            logger->set_level(spdlog::level::off);
        }
    }
}

SettingsDialog::SettingsDialog(std::shared_ptr<GUISettings> gui_settings,
                               std::shared_ptr<EmulatorSettingsImpl> emu_settings,
                               std::shared_ptr<IpcClient> ipc_client, Tab tab, QWidget* parent,
                               const GameInfo* game, bool customFromGlobal)
    : QDialog(parent), m_tab(tab), ui(new Ui::SettingsDialog),
      m_gui_settings(std::move(gui_settings)), m_emu_settings(std::move(emu_settings)),
      m_ipc_client(ipc_client), m_custom_settings_from_global(customFromGlobal) {
    ui->setupUi(this);

    // Store game info if provided
    if (game) {
        m_current_game = *game;
        m_game_serial = game->serial;
    }

    if (!IsGlobal() && m_custom_settings_from_global && !m_game_serial.empty()) {
        // We need to load game-specific settings
        m_original_settings = std::make_shared<EmulatorSettingsImpl>();
        *m_original_settings = *m_emu_settings; // Backup original

        // Create and load game-specific settings
        m_game_specific_settings = std::make_shared<EmulatorSettingsImpl>();
        m_game_specific_settings->Load("");            // Load global
        m_game_specific_settings->Load(m_game_serial); // Apply overrides

        // Use game-specific settings
        m_emu_settings.swap(m_game_specific_settings);

        this->setWindowTitle(tr("Custom Settings for %1 [%2]")
                                 .arg(QString::fromStdString(m_current_game.name),
                                      QString::fromStdString(m_game_serial)));
        ui->customSettingsLabel->setVisible(true);
        // These two have only global settings.
        ui->tabWidgetSettings->setTabVisible(static_cast<int>(Tab::Gui), false);
        ui->tabWidgetSettings->setTabVisible(static_cast<int>(Tab::Paths), false);
    } else if (IsGlobal()) {
        // config.json may have changed since, by hand or by shadPS5.
        m_emu_settings->Load();
        this->setWindowTitle(tr("Global Settings"));
        ui->customSettingsLabel->setVisible(false);
    }

    const SettingsDialogHelperTexts helptexts;
    // Paths
    SubscribeHelpText(ui->gameFoldersGroupBox, helptexts.settings.paths_gameDir);
    SubscribeHelpText(ui->gameFoldersListWidget, helptexts.settings.paths_gameDir);
    SubscribeHelpText(ui->addFolderButton, helptexts.settings.paths_gameDir_add);
    SubscribeHelpText(ui->removeFolderButton, helptexts.settings.paths_gameDir_remove);
    SubscribeHelpText(ui->dlcFolderGroupBox_2, helptexts.settings.paths_dlcDir);
    SubscribeHelpText(ui->currentDLCFolder, helptexts.settings.paths_dlcDir);
    SubscribeHelpText(ui->browseDLCButton, helptexts.settings.paths_dlcDir_browse);
    SubscribeHelpText(ui->sysFwGroupBox, helptexts.settings.paths_sysFwDir);
    SubscribeHelpText(ui->currentSysFwPath, helptexts.settings.paths_sysFwDir);
    SubscribeHelpText(ui->browseSysFwButton, helptexts.settings.paths_sysFwDir_browse);

    // General
    SubscribeHelpText(ui->ScanDepthGroupBox, helptexts.settings.general_scan_depth_combo);
    SubscribeHelpText(ui->ScanDepthComboBox, helptexts.settings.general_scan_depth_combo);
    SubscribeHelpText(ui->updaterGroupBox, helptexts.settings.general_updater);
    SubscribeHelpText(ui->updaterCheckBox, helptexts.settings.general_updater_check_startup);
    SubscribeHelpText(ui->changelogCheckBox, helptexts.settings.general_updater_changelog);
    SubscribeHelpText(ui->checkUpdateButton, helptexts.settings.general_updater_check_now);

    // Log
    SubscribeHelpText(ui->loggerGroupBox, helptexts.settings.log_section);
    SubscribeHelpText(ui->logFilter, helptexts.settings.log_filter);
    SubscribeHelpText(ui->logFilterLineEdit, helptexts.settings.log_filter);
    SubscribeHelpText(ui->logPresetsButton, helptexts.settings.log_presets);
    SubscribeHelpText(ui->logClassesButton, helptexts.settings.log_classes);
    SubscribeHelpText(ui->logFlushLevelGroupBox, helptexts.settings.log_flush_level);
    SubscribeHelpText(ui->logFlushLevelComboBox, helptexts.settings.log_flush_level);
    SubscribeHelpText(ui->enableLoggingCheckBox, helptexts.settings.log_enable);
    SubscribeHelpText(ui->logOpenLocationButton, helptexts.settings.log_open_location);
    SubscribeHelpText(ui->separateLogFilesCheckbox, helptexts.settings.log_separate_files);
    SubscribeHelpText(ui->logSyncCheckBox, helptexts.settings.log_sync);
    SubscribeHelpText(ui->logSkipDuplicateCheckBox, helptexts.settings.log_skip_duplicate);
    SubscribeHelpText(ui->logMaxSkipDurationGroupBox, helptexts.settings.log_max_skip_duration);
    SubscribeHelpText(ui->logMaxSkipDurationLineEdit, helptexts.settings.log_max_skip_duration);
    SubscribeHelpText(ui->logSizeLimitGroupBox, helptexts.settings.log_size_limit);
    SubscribeHelpText(ui->logSizeLimitLineEdit, helptexts.settings.log_size_limit);
    SubscribeHelpText(ui->logAppendCheckBox, helptexts.settings.log_append);
    SubscribeHelpText(ui->logTypeGroupBox, helptexts.settings.log_type);
    SubscribeHelpText(ui->logTypeComboBox, helptexts.settings.log_type);

    // GUI
    SubscribeHelpText(ui->GUIBackgroundImageGroupBox, helptexts.settings.gui_background_image);
    SubscribeHelpText(ui->backgroundImageOpacitySlider, helptexts.settings.gui_background_image);
    SubscribeHelpText(ui->showBackgroundImageCheckBox,
                      helptexts.settings.gui_show_background_image);
    SubscribeHelpText(ui->GUIMusicGroupBox, helptexts.settings.gui_music);
    SubscribeHelpText(ui->playBGMCheckBox, helptexts.settings.gui_music);
    SubscribeHelpText(ui->BGMVolumeSlider, helptexts.settings.gui_music_volume);
    SubscribeHelpText(ui->themeGroupBox, helptexts.settings.gui_theme);
    SubscribeHelpText(ui->themeComboBox, helptexts.settings.gui_theme);

    // Compatibility
    SubscribeHelpText(ui->CompatgroupBox, helptexts.settings.compat_section);
    SubscribeHelpText(ui->checkCompatibilityOnStartupCheckBox,
                      helptexts.settings.compat_check_on_startup);
    SubscribeHelpText(ui->updateCompatibilityButton, helptexts.settings.compat_update_button);

    // System
    SubscribeRowHelpText(ui->consoleLanguageComboBox, helptexts.settings.system_language);
    SubscribeRowHelpText(ui->dateFormatComboBox, helptexts.settings.system_date_format);
    SubscribeRowHelpText(ui->timeFormatComboBox, helptexts.settings.system_time_format);
    SubscribeRowHelpText(ui->timeZoneComboBox, helptexts.settings.system_time_zone);
    SubscribeRowHelpText(ui->summertimeAutoCheckBox, helptexts.settings.system_summertime);
    SubscribeRowHelpText(ui->trophyPopupDisabledCheckBox,
                         helptexts.settings.system_trophy_disabled);
    SubscribeRowHelpText(ui->trophySideComboBox, helptexts.settings.system_trophy_side);
    SubscribeRowHelpText(ui->trophyDurationSpinBox, helptexts.settings.system_trophy_duration);

    // Graphics
    SubscribeRowHelpText(ui->gpuComboBox, helptexts.settings.gpu_device);
    SubscribeRowHelpText(ui->windowWidthSpinBox, helptexts.settings.gpu_window_size);
    SubscribeRowHelpText(ui->windowHeightSpinBox, helptexts.settings.gpu_window_size);
    SubscribeRowHelpText(ui->fullScreenCheckBox, helptexts.settings.gpu_full_screen);
    SubscribeRowHelpText(ui->fullScreenModeComboBox, helptexts.settings.gpu_full_screen_mode);
    SubscribeRowHelpText(ui->presentModeComboBox, helptexts.settings.gpu_present_mode);
    SubscribeRowHelpText(ui->fpsCounterCheckBox, helptexts.settings.gpu_fps_counter);
    SubscribeRowHelpText(ui->readbacksModeComboBox, helptexts.settings.gpu_readbacks);
    SubscribeRowHelpText(ui->readbackLinearImagesCheckBox, helptexts.settings.gpu_readback_images);
    SubscribeRowHelpText(ui->directMemoryAccessCheckBox, helptexts.settings.gpu_dma);
    SubscribeRowHelpText(ui->submitDrawIntervalSpinBox, helptexts.settings.gpu_submit_interval);
    SubscribeRowHelpText(ui->userfaultfdCheckBox, helptexts.settings.gpu_userfaultfd);
    SubscribeRowHelpText(ui->pipelineCacheCheckBox, helptexts.settings.gpu_shader_cache);

    // Audio
    SubscribeRowHelpText(ui->volumeSlider, helptexts.settings.audio_volume);
    SubscribeHelpText(ui->volumeSpinBox, helptexts.settings.audio_volume);
    SubscribeRowHelpText(ui->audioBackendComboBox, helptexts.settings.audio_backend);
    SubscribeRowHelpText(ui->sdlMicDeviceComboBox, helptexts.settings.audio_mic_device);
    SubscribeRowHelpText(ui->sdlMainDeviceComboBox, helptexts.settings.audio_main_device);
    SubscribeRowHelpText(ui->sdlPadSpkDeviceComboBox, helptexts.settings.audio_padspk_device);
    SubscribeRowHelpText(ui->openalMainDeviceComboBox, helptexts.settings.audio_openal_main_device);
    SubscribeRowHelpText(ui->openalPadSpkDeviceComboBox,
                         helptexts.settings.audio_openal_padspk_device);
    SubscribeRowHelpText(ui->openalMicDeviceComboBox, helptexts.settings.audio_openal_mic_device);
    SubscribeRowHelpText(ui->openalHrtfComboBox, helptexts.settings.audio_openal_hrtf);
    SubscribeRowHelpText(ui->openalOutputModeComboBox, helptexts.settings.audio_openal_output);

    // Input
    SubscribeRowHelpText(ui->cursorStateComboBox, helptexts.settings.input_cursor);
    SubscribeRowHelpText(ui->cursorTimeoutSpinBox, helptexts.settings.input_cursor_timeout);
    SubscribeRowHelpText(ui->circleEnterCheckBox, helptexts.settings.input_circle_enter);

    // Debug
    SubscribeRowHelpText(ui->vkValidationCheckBox, helptexts.settings.debug_vk_validation);
    SubscribeRowHelpText(ui->vkCrashDiagnosticCheckBox, helptexts.settings.debug_vk_crash);
    SubscribeRowHelpText(ui->vkHostMarkersCheckBox, helptexts.settings.debug_vk_host);
    SubscribeRowHelpText(ui->vkGuestMarkersCheckBox, helptexts.settings.debug_vk_guest);
    SubscribeRowHelpText(ui->dumpShadersCheckBox, helptexts.settings.debug_dump_shaders);
    SubscribeRowHelpText(ui->shaderCollectCheckBox, helptexts.settings.debug_shader_collect);
    SubscribeRowHelpText(ui->nullGpuCheckBox, helptexts.settings.debug_null_gpu);
    SubscribeRowHelpText(ui->logExceptionsCheckBox, helptexts.settings.debug_log_exceptions);
    SubscribeRowHelpText(ui->redzonePatchesCheckBox, helptexts.settings.debug_redzone);
    SubscribeRowHelpText(ui->aslrCheckBox, helptexts.settings.debug_aslr);
    SubscribeRowHelpText(ui->aslrSeedSpinBox, helptexts.settings.debug_aslr_seed);

    PopulateComboBoxes();
    PathTabConnections();
    OtherConnections();

    if (!IsGlobal()) {
        MapUIControls();
        DisableNonOverrideableSettings();
    }

    LoadValuesFromConfig();

    HandleButtonBox();
}

SettingsDialog::~SettingsDialog() {
    // Clean up game-specific settings when dialog closes
    if (m_game_specific_settings) {
        // If we swapped settings, swap them back
        if (!IsGlobal() && m_custom_settings_from_global) {
            if (m_original_settings) {
                // Restore original settings
                m_emu_settings.swap(m_game_specific_settings);
            }
        }

        // Clear the shared_ptr
        m_game_specific_settings.reset();
    }

    // Also clear original settings
    if (m_original_settings) {
        m_original_settings.reset();
    }
}

void SettingsDialog::open() {
    QDialog::open();
    ui->tabWidgetSettings->setCurrentIndex(static_cast<int>(m_tab));
}

// Selects the entry with this value. A value that the list doesn't have, such as a device that's
// not connected now, is added to it, so that saving doesn't change it.
static void SelectValue(QComboBox* combo_box, const QVariant& value) {
    int index = combo_box->findData(value);
    if (index < 0) {
        combo_box->addItem(value.toString(), value);
        index = combo_box->count() - 1;
    }
    combo_box->setCurrentIndex(index);
}

// What's selected or typed in a list of devices.
static QString DeviceName(const QComboBox* combo_box) {
    const QString text = combo_box->currentText().trimmed();
    const int index = combo_box->findText(text);
    if (index >= 0) {
        return combo_box->itemData(index).toString();
    }
    return text.isEmpty() ? QStringLiteral("Default Device") : text;
}

// The names of the connected playback or recording devices, as shadPS5 has them.
static QStringList GetAudioDevices(bool recording) {
    QStringList names;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        qWarning() << "Failed to initialize SDL's audio:" << SDL_GetError();
        return names;
    }
    int count = 0;
    if (SDL_AudioDeviceID* devices = recording ? SDL_GetAudioRecordingDevices(&count)
                                               : SDL_GetAudioPlaybackDevices(&count)) {
        for (int i = 0; i < count; ++i) {
            const char* name = SDL_GetAudioDeviceName(devices[i]);
            if (name != nullptr && !names.contains(QString::fromUtf8(name))) {
                names.append(QString::fromUtf8(name));
            }
        }
        SDL_free(devices);
    }
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    return names;
}

// ---------------------------- Help text ----------------------------
void SettingsDialog::SubscribeHelpText(QObject* object, const QString& text) {
    m_descriptions[object] = text;
    object->installEventFilter(this);
}

void SettingsDialog::SubscribeRowHelpText(QWidget* widget, const QString& text) {
    SubscribeHelpText(widget, text);
    if (auto* form = qobject_cast<QFormLayout*>(widget->parentWidget()->layout())) {
        if (QWidget* label = form->labelForField(widget)) {
            SubscribeHelpText(label, text);
        }
    }
}

bool SettingsDialog::eventFilter(QObject* object, QEvent* event) {
    if (!m_descriptions.contains(object))
        return QDialog::eventFilter(object, event);

    if (event->type() == QEvent::Enter) {
        ui->descriptionText->setText(m_descriptions[object].replace("\\n", "\n"));
    } else if (event->type() == QEvent::Leave) {
        ui->descriptionText->setText(
            tr("Point your mouse at an option to display its description."));
    }

    return QDialog::eventFilter(object, event);
}

// ---------------------------- Path Tab Connections (UI only) ----------------------------
void SettingsDialog::PathTabConnections() {
    // -------------- Games Folder --------------------------------------------------------
    auto* list = ui->gameFoldersListWidget;

    // Enable drag & drop internal reordering (UI only)
    list->setDragDropMode(QAbstractItemView::InternalMove);
    list->setDefaultDropAction(Qt::MoveAction);
    list->setDragEnabled(true);
    list->setAcceptDrops(true);
    list->setDropIndicatorShown(true);

    // --- Add folder (UI only) ---
    connect(ui->addFolderButton, &QPushButton::clicked, this, [this]() {
        const QString sel =
            QFileDialog::getExistingDirectory(this, tr("Directory to install games"));
        if (sel.isEmpty())
            return;

        const auto path = Common::FS::PathFromQString(sel);
        if (!std::filesystem::exists(path)) {
            QMessageBox::warning(this, tr("Invalid Path"), tr("Selected folder does not exist."));
            return;
        }

        // Prevent duplicates by comparing raw text entries (UI-level)
        for (int i = 0; i < ui->gameFoldersListWidget->count(); ++i) {
            if (ui->gameFoldersListWidget->item(i)->text() == sel) {
                QMessageBox::warning(this, tr("Duplicate Path"),
                                     tr("This folder is already added."));
                return;
            }
        }

        auto* item = new QListWidgetItem(sel);
        item->setIcon(style()->standardIcon(QStyle::SP_DirIcon));
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
        ui->gameFoldersListWidget->addItem(item);
    });

    // --- Remove folder (UI only) ---
    connect(ui->removeFolderButton, &QPushButton::clicked, this, [this]() {
        auto* item = ui->gameFoldersListWidget->currentItem();
        if (item)
            delete item;
    });

    // Enable/disable remove button depending on selection
    connect(list, &QListWidget::itemSelectionChanged, this, [this]() {
        ui->removeFolderButton->setEnabled(!ui->gameFoldersListWidget->selectedItems().isEmpty());
    });

    // --- Double-click opens folder ---
    connect(list, &QListWidget::itemDoubleClicked, this, [](QListWidgetItem* item) {
        if (item)
            QDesktopServices::openUrl(QUrl::fromLocalFile(item->text()));
    });

    // --- Context menu (UI only): open / remove / toggle ---
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(list, &QListWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        auto* item = ui->gameFoldersListWidget->itemAt(pos);
        if (!item)
            return;

        QMenu menu(this);
        QAction* openAction = menu.addAction(tr("Open Folder"));
        QAction* removeAction = menu.addAction(tr("Remove"));
        QAction* toggleAction =
            menu.addAction(item->checkState() == Qt::Checked ? tr("Disable") : tr("Enable"));

        QAction* chosen = menu.exec(ui->gameFoldersListWidget->mapToGlobal(pos));
        if (!chosen)
            return;

        if (chosen == openAction) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(item->text()));
        } else if (chosen == removeAction) {
            delete item;
        } else if (chosen == toggleAction) {
            item->setCheckState(item->checkState() == Qt::Checked ? Qt::Unchecked : Qt::Checked);
        }
    });

    // ------------------Addon Folder ----------------------------------------------------------
    connect(ui->browseDLCButton, &QPushButton::clicked, this, [this]() {
        const auto dlc_folder_path = m_emu_settings->GetAddonInstallDir();
        QString initial_path;
        Common::FS::PathToQString(initial_path, dlc_folder_path);

        QString dlc_folder_path_string =
            QFileDialog::getExistingDirectory(this, tr("Select directory for DLC"), initial_path);

        auto file_path = Common::FS::PathFromQString(dlc_folder_path_string);
        if (!file_path.empty()) {
            ui->currentDLCFolder->setText(dlc_folder_path_string);
        }
    });
    // -----------System Firmware Folder
    // --------------------------------------------------------------
    connect(ui->browseSysFwButton, &QPushButton::clicked, this, [this]() {
        const auto sys_fw_path = m_emu_settings->GetSysFwDir();
        QString initial_path;
        Common::FS::PathToQString(initial_path, sys_fw_path);

        QString sys_fw_path_string = QFileDialog::getExistingDirectory(
            this, tr("Select the system firmware folder"), initial_path);

        auto file_path = Common::FS::PathFromQString(sys_fw_path_string);
        if (!file_path.empty()) {
            ui->currentSysFwPath->setText(sys_fw_path_string);
        }
    });
}

// ---------------------------- Non-Path Connections ----------------------------
void SettingsDialog::OtherConnections() {

    // ------------------ Gui tab --------------------------------------------------------
    connect(ui->BGMVolumeSlider, &QSlider::valueChanged, this,
            [](int value) { BackgroundMusicPlayer::getInstance().SetVolume(value); });

#ifdef ENABLE_UPDATER
    connect(ui->checkUpdateButton, &QPushButton::clicked, this, [this]() {
        auto checkUpdate = new CheckUpdate(m_gui_settings, true);
        checkUpdate->exec();
    });
#else
    ui->updaterGroupBox->setVisible(false);
#endif

    connect(ui->updateCompatibilityButton, &QPushButton::clicked, this,
            &SettingsDialog::CompatUpdateRequested);

    // ------------------ Audio tab ------------------------------------------------------
    connect(ui->volumeSlider, &QSlider::valueChanged, ui->volumeSpinBox, &QSpinBox::setValue);
    connect(ui->volumeSpinBox, &QSpinBox::valueChanged, ui->volumeSlider, &QSlider::setValue);

    // ------------------ What the other settings make unused ----------------------------
    const auto update_unused = [this] {
        const bool is_openal = ui->audioBackendComboBox->currentData().toInt() == 1;
        ui->sdlGroupBox->setEnabled(!is_openal);
        ui->openalGroupBox->setEnabled(is_openal);
        ui->cursorTimeoutSpinBox->setEnabled(ui->cursorStateComboBox->currentData().toInt() == 1);
        ui->aslrSeedSpinBox->setEnabled(ui->aslrCheckBox->isChecked());
        ui->trophySideComboBox->setEnabled(!ui->trophyPopupDisabledCheckBox->isChecked());
        ui->trophyDurationSpinBox->setEnabled(!ui->trophyPopupDisabledCheckBox->isChecked());
    };
    connect(ui->audioBackendComboBox, &QComboBox::currentIndexChanged, this, update_unused);
    connect(ui->cursorStateComboBox, &QComboBox::currentIndexChanged, this, update_unused);
    connect(ui->aslrCheckBox, &QCheckBox::toggled, this, update_unused);
    connect(ui->trophyPopupDisabledCheckBox, &QCheckBox::toggled, this, update_unused);
    update_unused();

    // ------------------ Only for other systems -----------------------------------------
#ifndef _WIN32
    ui->redzonePatchesCheckBox->setVisible(false);
#endif
#ifndef __linux__
    ui->userfaultfdCheckBox->setVisible(false);
#endif

    // ------------------ Log tab --------------------------------------------------------
    connect(ui->logOpenLocationButton, &QPushButton::clicked, this, []() {
        QString userPath;
        Common::FS::PathToQString(userPath, Common::FS::GetUserPath(Common::FS::PathType::LogDir));
        QDesktopServices::openUrl(QUrl::fromLocalFile(userPath));
    });

    connect(ui->logSkipDuplicateCheckBox, &QPushButton::clicked, this, [this]() {
        ui->logMaxSkipDurationGroupBox->setVisible(!ui->logMaxSkipDurationGroupBox->isVisible());
    });

    connect(ui->logPresetsButton, &QPushButton::clicked, this, [this]() {
        auto dlg = new LogPresetsDialog(m_gui_settings, this);
        connect(dlg, &LogPresetsDialog::PresetChosen, this,
                [this](const QString& filter) { ui->logFilterLineEdit->setText(filter); });
        dlg->exec();
    });

    connect(ui->logClassesButton, &QPushButton::clicked, this, [this]() {
        auto dlg = new LogClassesDialog(ui->logFilterLineEdit->text(), this);
        connect(dlg, &LogClassesDialog::FilterChosen, this,
                [this](const QString& filter) { ui->logFilterLineEdit->setText(filter); });
        dlg->exec();
    });
}

// ---------------------------- Load from backend to UI ----------------------------
void SettingsDialog::LoadValuesFromConfig() {

    // ------------------ GUI tab --------------------------------------------------------
    {
        const QString current_theme =
            m_gui_settings->GetValue(GUI::meta_currentStylesheet).toString();
        const int idx = ui->themeComboBox->findData(current_theme);
        if (idx >= 0) {
            ui->themeComboBox->setCurrentIndex(idx);
        } else {
            ui->themeComboBox->addItem(current_theme + tr(" (missing)"), current_theme);
            ui->themeComboBox->setCurrentIndex(ui->themeComboBox->count() - 1);
        }
    }
    ui->playBGMCheckBox->setChecked(m_gui_settings->GetValue(GUI::game_list_play_bg).toBool());
    ui->BGMVolumeSlider->setValue(m_gui_settings->GetValue(GUI::game_list_bg_volume).toInt());
    ui->showBackgroundImageCheckBox->setChecked(
        m_gui_settings->GetValue(GUI::game_list_showBackgroundImage).toBool());
    ui->backgroundImageOpacitySlider->setValue(
        m_gui_settings->GetValue(GUI::game_list_backgroundImageOpacity).toInt());
    ui->checkCompatibilityOnStartupCheckBox->setChecked(
        m_gui_settings->GetValue(GUI::compatibility_check_on_startup).toBool());
    {
        const int stored_id = m_emu_settings->GetConsoleLanguage();
        const int row = static_cast<int>(consoleLanguageIds.indexOf(stored_id));
        ui->consoleLanguageComboBox->setCurrentIndex(row >= 0 ? row
                                                              : consoleLanguageIds.indexOf(1));
    }
#ifdef ENABLE_UPDATER
    ui->updaterCheckBox->setChecked(
        m_gui_settings->GetValue(GUI::general_check_gui_updates).toBool());
    ui->changelogCheckBox->setChecked(
        m_gui_settings->GetValue(GUI::general_show_changelog).toBool());
#endif

    // ------------------ System tab ------------------------------------------------------
    SelectValue(ui->dateFormatComboBox, static_cast<int>(m_emu_settings->GetDateFormat()));
    SelectValue(ui->timeFormatComboBox, static_cast<int>(m_emu_settings->GetTimeFormat()));
    SelectValue(ui->timeZoneComboBox, QString::fromStdString(m_emu_settings->GetTimeZone()));
    ui->summertimeAutoCheckBox->setChecked(m_emu_settings->IsSummertimeAuto());
    ui->trophyPopupDisabledCheckBox->setChecked(m_emu_settings->IsTrophyPopupDisabled());
    SelectValue(ui->trophySideComboBox,
                QString::fromStdString(m_emu_settings->GetTrophyNotificationSide()));
    ui->trophyDurationSpinBox->setValue(m_emu_settings->GetTrophyNotificationDuration());

    // ------------------ Graphics tab ----------------------------------------------------
    SelectValue(ui->gpuComboBox, static_cast<int>(m_emu_settings->GetGpuId()));
    ui->windowWidthSpinBox->setValue(m_emu_settings->GetWindowWidth());
    ui->windowHeightSpinBox->setValue(m_emu_settings->GetWindowHeight());
    ui->fullScreenCheckBox->setChecked(m_emu_settings->IsFullScreen());
    SelectValue(ui->fullScreenModeComboBox,
                QString::fromStdString(m_emu_settings->GetFullScreenMode()));
    SelectValue(ui->presentModeComboBox, QString::fromStdString(m_emu_settings->GetPresentMode()));
    ui->fpsCounterCheckBox->setChecked(m_emu_settings->IsShowFpsCounter());
    SelectValue(ui->readbacksModeComboBox, static_cast<int>(m_emu_settings->GetReadbacksMode()));
    ui->readbackLinearImagesCheckBox->setChecked(m_emu_settings->IsReadbackLinearImagesEnabled());
    ui->directMemoryAccessCheckBox->setChecked(m_emu_settings->IsDirectMemoryAccessEnabled());
    ui->submitDrawIntervalSpinBox->setValue(m_emu_settings->GetSubmitDrawInterval());
    ui->userfaultfdCheckBox->setChecked(m_emu_settings->IsUserfaultfd());
    ui->pipelineCacheCheckBox->setChecked(m_emu_settings->IsPipelineCacheEnabled());

    // ------------------ Audio tab -------------------------------------------------------
    ui->volumeSlider->setValue(m_emu_settings->GetVolumeSlider());
    SelectValue(ui->audioBackendComboBox, static_cast<int>(m_emu_settings->GetAudioBackend()));
    SelectValue(ui->sdlMicDeviceComboBox,
                QString::fromStdString(m_emu_settings->GetSdlMicDevice()));
    SelectValue(ui->sdlMainDeviceComboBox,
                QString::fromStdString(m_emu_settings->GetSdlMainOutputDevice()));
    SelectValue(ui->sdlPadSpkDeviceComboBox,
                QString::fromStdString(m_emu_settings->GetSdlPadSpkOutputDevice()));
    SelectValue(ui->openalMainDeviceComboBox,
                QString::fromStdString(m_emu_settings->GetOpenALMainOutputDevice()));
    SelectValue(ui->openalPadSpkDeviceComboBox,
                QString::fromStdString(m_emu_settings->GetOpenALPadSpkOutputDevice()));
    SelectValue(ui->openalMicDeviceComboBox,
                QString::fromStdString(m_emu_settings->GetOpenALMicDevice()));
    SelectValue(ui->openalHrtfComboBox, static_cast<int>(m_emu_settings->GetOpenALHrtf()));
    SelectValue(ui->openalOutputModeComboBox,
                static_cast<int>(m_emu_settings->GetOpenALOutputMode()));

    // ------------------ Input tab -------------------------------------------------------
    SelectValue(ui->cursorStateComboBox, static_cast<int>(m_emu_settings->GetCursorState()));
    ui->cursorTimeoutSpinBox->setValue(m_emu_settings->GetCursorHideTimeout());
    ui->circleEnterCheckBox->setChecked(m_emu_settings->IsCircleEnter());

    // ------------------ Debug tab -------------------------------------------------------
    ui->vkValidationCheckBox->setChecked(m_emu_settings->IsVkValidationEnabled());
    ui->vkCrashDiagnosticCheckBox->setChecked(m_emu_settings->IsVkCrashDiagnosticEnabled());
    ui->vkHostMarkersCheckBox->setChecked(m_emu_settings->IsVkHostMarkers());
    ui->vkGuestMarkersCheckBox->setChecked(m_emu_settings->IsVkGuestMarkers());
    ui->dumpShadersCheckBox->setChecked(m_emu_settings->IsDumpShaders());
    ui->shaderCollectCheckBox->setChecked(m_emu_settings->IsShaderCollect());
    ui->nullGpuCheckBox->setChecked(m_emu_settings->IsNullGpu());
    ui->logExceptionsCheckBox->setChecked(m_emu_settings->IsLogExceptions());
    ui->redzonePatchesCheckBox->setChecked(m_emu_settings->IsRedzonePatches());
    ui->aslrCheckBox->setChecked(m_emu_settings->IsAslr());
    ui->aslrSeedSpinBox->setValue(m_emu_settings->GetAslrSeed());

    // ------------------ Log tab --------------------------------------------------------
    ui->logAppendCheckBox->setChecked(m_emu_settings->IsLogAppend());
    ui->enableLoggingCheckBox->setChecked(m_emu_settings->IsLogEnable());
    ui->logFilterLineEdit->setText(QString::fromStdString(m_emu_settings->GetLogFilter()));
    {
        // Index 0 is "(default)" and stands for the empty string.
        const int idx = ui->logFlushLevelComboBox->findText(
            QString::fromStdString(m_emu_settings->GetLogFlushLevel()));
        ui->logFlushLevelComboBox->setCurrentIndex(idx > 0 ? idx : 0);
    }
    ui->separateLogFilesCheckbox->setChecked(m_emu_settings->IsLogSeparate());
    ui->logSizeLimitLineEdit->setValue(m_emu_settings->GetLogSizeLimit());
    ui->logSyncCheckBox->setChecked(m_emu_settings->IsLogSync());

    ui->logSkipDuplicateCheckBox->setChecked(m_emu_settings->IsLogSkipDuplicate());
    ui->logMaxSkipDurationGroupBox->setVisible(ui->logSkipDuplicateCheckBox->isChecked());
    ui->logMaxSkipDurationLineEdit->setValue(m_emu_settings->GetLogMaxSkipDuration());

#ifdef _WIN32
    std::string logType = m_emu_settings->GetLogType();
    QString translatedText_logType = logTypeMap.key(QString::fromStdString(logType));
    if (!translatedText_logType.isEmpty()) {
        ui->logTypeComboBox->setCurrentText(translatedText_logType);
    }
#else
    ui->logTypeGroupBox->setVisible(false);
#endif

    // ------------------ Games Folder --------------------------------------------------------
    ui->gameFoldersListWidget->clear();
    const auto& dirs = m_emu_settings->GetAllGameInstallDirs();
    for (const auto& entry : dirs) {
        QString qpath;
        Common::FS::PathToQString(qpath, entry.path);

        auto* item = new QListWidgetItem(qpath);
        item->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsSelectable | Qt::ItemIsEnabled);
        item->setCheckState(entry.enabled ? Qt::Checked : Qt::Unchecked);
        item->setIcon(style()->standardIcon(QStyle::SP_DirIcon));

        if (!std::filesystem::exists(entry.path)) {
            item->setForeground(Qt::red);
            item->setToolTip(tr("This path does not exist on disk."));
        } else {
            item->setToolTip(QString());
        }

        ui->gameFoldersListWidget->addItem(item);
    }
    // ------------------ Addon Folder --------------------------------------------------------
    const auto dlc_folder_path = m_emu_settings->GetAddonInstallDir();
    QString dlc_folder_path_string;
    Common::FS::PathToQString(dlc_folder_path_string, dlc_folder_path);
    ui->currentDLCFolder->setText(dlc_folder_path_string);
    // ------------------ System Firmware Folder--------------------------------------------------
    const auto sys_fw_path = m_emu_settings->GetSysFwDir();
    QString sys_fw_path_string;
    Common::FS::PathToQString(sys_fw_path_string, sys_fw_path);
    ui->currentSysFwPath->setText(sys_fw_path_string);
    // ----------GUI Settings --------------------------------------
    ui->ScanDepthComboBox->setCurrentIndex(
        m_gui_settings->GetValue(GUI::general_directory_depth_scanning).toInt() - 1);
}

// ---------------------------- Compare backend vs UI ----------------------------
bool SettingsDialog::IsGameFoldersChanged() const {
    // Compare game install dirs
    auto backend = m_emu_settings->GetAllGameInstallDirs();
    std::vector<GameInstallDir> ui_dirs;

    ui_dirs.reserve(ui->gameFoldersListWidget->count());
    for (int i = 0; i < ui->gameFoldersListWidget->count(); ++i) {
        auto* item = ui->gameFoldersListWidget->item(i);
        GameInstallDir d;
        d.path = Common::FS::PathFromQString(item->text());
        d.enabled = (item->checkState() == Qt::Checked);
        ui_dirs.push_back(d);
    }

    if (backend != ui_dirs)
        return true;

    // Compare scan depth
    int backend_depth = m_gui_settings->GetValue(GUI::general_directory_depth_scanning).toInt();
    int ui_depth = ui->ScanDepthComboBox->currentIndex() + 1;
    if (backend_depth != ui_depth)
        return true;

    return false;
}

void SettingsDialog::ApplyValuesToBackend() {
    const bool is_specific = !IsGlobal();

    std::vector<GameInstallDir> dirs;
    dirs.reserve(ui->gameFoldersListWidget->count());

    // ------------------ GUI tab --------------------------------------------------------
    {
        const QString new_theme = ui->themeComboBox->currentData().toString();
        const QString prev_theme = m_gui_settings->GetValue(GUI::meta_currentStylesheet).toString();
        if (!new_theme.isEmpty() && new_theme != prev_theme) {
            m_gui_settings->SetValue(GUI::meta_currentStylesheet, new_theme);
            emit ThemeChanged();
        }
    }

    m_gui_settings->SetValue(GUI::general_directory_depth_scanning,
                             ui->ScanDepthComboBox->currentIndex() + 1);
    m_gui_settings->SetValue(GUI::game_list_play_bg, ui->playBGMCheckBox->isChecked());
    m_gui_settings->SetValue(GUI::game_list_bg_volume, ui->BGMVolumeSlider->value());
    m_gui_settings->SetValue(GUI::game_list_showBackgroundImage,
                             ui->showBackgroundImageCheckBox->isChecked());
    m_gui_settings->SetValue(GUI::game_list_backgroundImageOpacity,
                             ui->backgroundImageOpacitySlider->value());
    m_gui_settings->SetValue(GUI::compatibility_check_on_startup,
                             ui->checkCompatibilityOnStartupCheckBox->isChecked());
    if (const int row = ui->consoleLanguageComboBox->currentIndex();
        row >= 0 && row < consoleLanguageIds.size()) {
        m_emu_settings->SetConsoleLanguage(consoleLanguageIds[row], is_specific);
    }
#ifdef ENABLE_UPDATER
    m_gui_settings->SetValue(GUI::general_show_changelog, ui->changelogCheckBox->isChecked());
    m_gui_settings->SetValue(GUI::general_check_gui_updates, ui->updaterCheckBox->isChecked());
#endif

    // ------------------ System tab ------------------------------------------------------
    m_emu_settings->SetDateFormat(ui->dateFormatComboBox->currentData().toInt(), is_specific);
    m_emu_settings->SetTimeFormat(ui->timeFormatComboBox->currentData().toInt(), is_specific);
    m_emu_settings->SetTimeZone(ui->timeZoneComboBox->currentData().toString().toStdString(),
                                is_specific);
    m_emu_settings->SetSummertimeAuto(ui->summertimeAutoCheckBox->isChecked(), is_specific);
    m_emu_settings->SetTrophyPopupDisabled(ui->trophyPopupDisabledCheckBox->isChecked(),
                                           is_specific);
    m_emu_settings->SetTrophyNotificationSide(
        ui->trophySideComboBox->currentData().toString().toStdString(), is_specific);
    m_emu_settings->SetTrophyNotificationDuration(ui->trophyDurationSpinBox->value(), is_specific);

    // ------------------ Graphics tab ----------------------------------------------------
    m_emu_settings->SetGpuId(ui->gpuComboBox->currentData().toInt(), is_specific);
    m_emu_settings->SetWindowWidth(ui->windowWidthSpinBox->value(), is_specific);
    m_emu_settings->SetWindowHeight(ui->windowHeightSpinBox->value(), is_specific);
    m_emu_settings->SetFullScreen(ui->fullScreenCheckBox->isChecked(), is_specific);
    m_emu_settings->SetFullScreenMode(
        ui->fullScreenModeComboBox->currentData().toString().toStdString(), is_specific);
    m_emu_settings->SetPresentMode(ui->presentModeComboBox->currentData().toString().toStdString(),
                                   is_specific);
    m_emu_settings->SetShowFpsCounter(ui->fpsCounterCheckBox->isChecked(), is_specific);
    m_emu_settings->SetReadbacksMode(ui->readbacksModeComboBox->currentData().toInt(), is_specific);
    m_emu_settings->SetReadbackLinearImagesEnabled(ui->readbackLinearImagesCheckBox->isChecked(),
                                                   is_specific);
    m_emu_settings->SetDirectMemoryAccessEnabled(ui->directMemoryAccessCheckBox->isChecked(),
                                                 is_specific);
    m_emu_settings->SetSubmitDrawInterval(ui->submitDrawIntervalSpinBox->value(), is_specific);
    m_emu_settings->SetUserfaultfd(ui->userfaultfdCheckBox->isChecked(), is_specific);
    m_emu_settings->SetPipelineCacheEnabled(ui->pipelineCacheCheckBox->isChecked(), is_specific);

    // ------------------ Audio tab -------------------------------------------------------
    m_emu_settings->SetVolumeSlider(ui->volumeSlider->value(), is_specific);
    m_emu_settings->SetAudioBackend(ui->audioBackendComboBox->currentData().toInt(), is_specific);
    m_emu_settings->SetSdlMicDevice(
        ui->sdlMicDeviceComboBox->currentData().toString().toStdString(), is_specific);
    m_emu_settings->SetSdlMainOutputDevice(
        ui->sdlMainDeviceComboBox->currentData().toString().toStdString(), is_specific);
    m_emu_settings->SetSdlPadSpkOutputDevice(
        ui->sdlPadSpkDeviceComboBox->currentData().toString().toStdString(), is_specific);
    m_emu_settings->SetOpenALMainOutputDevice(
        DeviceName(ui->openalMainDeviceComboBox).toStdString(), is_specific);
    m_emu_settings->SetOpenALPadSpkOutputDevice(
        DeviceName(ui->openalPadSpkDeviceComboBox).toStdString(), is_specific);
    m_emu_settings->SetOpenALMicDevice(DeviceName(ui->openalMicDeviceComboBox).toStdString(),
                                       is_specific);
    m_emu_settings->SetOpenALHrtf(ui->openalHrtfComboBox->currentData().toInt(), is_specific);
    m_emu_settings->SetOpenALOutputMode(ui->openalOutputModeComboBox->currentData().toInt(),
                                        is_specific);

    // A running game takes its new volume at once.
    auto& state = *EmulatorState::GetInstance();
    if (state.IsGameRunning() && (IsGlobal() || state.GetRunningGameSerial() == m_game_serial)) {
        m_ipc_client->adjustVol(ui->volumeSlider->value(), is_specific);
    }

    // ------------------ Input tab -------------------------------------------------------
    m_emu_settings->SetCursorState(ui->cursorStateComboBox->currentData().toInt(), is_specific);
    m_emu_settings->SetCursorHideTimeout(ui->cursorTimeoutSpinBox->value(), is_specific);
    m_emu_settings->SetCircleEnter(ui->circleEnterCheckBox->isChecked(), is_specific);

    // ------------------ Debug tab -------------------------------------------------------
    m_emu_settings->SetVkValidationEnabled(ui->vkValidationCheckBox->isChecked(), is_specific);
    m_emu_settings->SetVkCrashDiagnosticEnabled(ui->vkCrashDiagnosticCheckBox->isChecked(),
                                                is_specific);
    m_emu_settings->SetVkHostMarkers(ui->vkHostMarkersCheckBox->isChecked(), is_specific);
    m_emu_settings->SetVkGuestMarkers(ui->vkGuestMarkersCheckBox->isChecked(), is_specific);
    m_emu_settings->SetDumpShaders(ui->dumpShadersCheckBox->isChecked(), is_specific);
    m_emu_settings->SetShaderCollect(ui->shaderCollectCheckBox->isChecked(), is_specific);
    m_emu_settings->SetNullGpu(ui->nullGpuCheckBox->isChecked(), is_specific);
    m_emu_settings->SetLogExceptions(ui->logExceptionsCheckBox->isChecked(), is_specific);
    m_emu_settings->SetRedzonePatches(ui->redzonePatchesCheckBox->isChecked(), is_specific);
    m_emu_settings->SetAslr(ui->aslrCheckBox->isChecked(), is_specific);
    m_emu_settings->SetAslrSeed(static_cast<u32>(ui->aslrSeedSpinBox->value()), is_specific);

    // ------------------ Log tab --------------------------------------------------------
    m_emu_settings->SetLogAppend(ui->logAppendCheckBox->isChecked(), is_specific);
    m_emu_settings->SetLogEnable(ui->enableLoggingCheckBox->isChecked(), is_specific);
    m_emu_settings->SetLogFilter(ui->logFilterLineEdit->text().toStdString(), is_specific);
    m_emu_settings->SetLogFlushLevel(ui->logFlushLevelComboBox->currentIndex() > 0
                                         ? ui->logFlushLevelComboBox->currentText().toStdString()
                                         : std::string{},
                                     is_specific);
    m_emu_settings->SetLogMaxSkipDuration(ui->logMaxSkipDurationLineEdit->value(), is_specific);
    m_emu_settings->SetLogSeparate(ui->separateLogFilesCheckbox->isChecked(), is_specific);
    m_emu_settings->SetLogSizeLimit(ui->logSizeLimitLineEdit->value(), is_specific);
    m_emu_settings->SetLogSkipDuplicate(ui->logSkipDuplicateCheckBox->isChecked(), is_specific);
    m_emu_settings->SetLogSync(ui->logSyncCheckBox->isChecked(), is_specific);

#ifdef _WIN32
    m_emu_settings->SetLogType(logTypeMap.value(ui->logTypeComboBox->currentText()).toStdString(),
                               is_specific);
#endif

    // ------------------ Paths tab --------------------------------------------------------
    for (int i = 0; i < ui->gameFoldersListWidget->count(); ++i) {
        auto* item = ui->gameFoldersListWidget->item(i);
        GameInstallDir d;
        d.path = Common::FS::PathFromQString(item->text());
        d.enabled = (item->checkState() == Qt::Checked);
        dirs.push_back(std::move(d));
    }
    m_emu_settings->SetAllGameInstallDirs(dirs);
    m_emu_settings->SetAddonInstallDir(Common::FS::PathFromQString(ui->currentDLCFolder->text()));
    m_emu_settings->SetSysFwDir(Common::FS::PathFromQString(ui->currentSysFwPath->text()));
    // The users have their folders in it.
    UserSettings.Load();
}

// ---------------------------- Button box handling ----------------------------
void SettingsDialog::HandleButtonBox() {
    connect(ui->buttonBox, &QDialogButtonBox::rejected, this, &QWidget::close);

    connect(ui->buttonBox, &QDialogButtonBox::clicked, this, [this](QAbstractButton* button) {
        auto* applyBtn = ui->buttonBox->button(QDialogButtonBox::Apply);
        auto* saveBtn = ui->buttonBox->button(QDialogButtonBox::Save);
        auto* restoreBtn = ui->buttonBox->button(QDialogButtonBox::RestoreDefaults);
        auto* closeBtn = ui->buttonBox->button(QDialogButtonBox::Close);

        // APPLY: update backend, persist, and emit only if changed
        if (button == applyBtn) {
            bool changed = IsGameFoldersChanged();
            ApplyValuesToBackend();

            if (changed) {
                emit GameFoldersChanged();
            }

            if (IsGlobal()) {
                // shadPS5 reads the settings from config.json.
                if (!m_emu_settings->Save()) {
                    QMessageBox::warning(this, tr("Error"), tr("Failed to save global settings."));
                }
            } else {
                // Save game-specific overrides immediately
                if (!m_emu_settings->Save(m_game_serial)) {
                    QMessageBox::warning(this, tr("Error"), tr("Failed to save game settings."));
                } else {
                    QMessageBox::information(this, tr("Settings Applied"),
                                             tr("Game-specific settings have been saved."));
                }
            }
            return;
        }

        // SAVE: apply, emit if changed, then persist and close
        if (button == saveBtn) {
            bool changed = IsGameFoldersChanged();
            ApplyValuesToBackend();

            if (changed) {
                emit GameFoldersChanged();
            }

            if (IsGlobal()) {
                // Save global settings
                if (!m_emu_settings->Save()) {
                    QMessageBox::warning(this, tr("Error"), tr("Failed to save global settings."));
                    return;
                }
            } else {
                // Save game-specific overrides
                if (!m_emu_settings->Save(m_game_serial)) {
                    QMessageBox::warning(this, tr("Error"), tr("Failed to save game settings."));
                    return;
                }
            }

            close();
            Q_EMIT EmuSettingsApplied();
            return;
        }

        if (button == restoreBtn) {
            QString message =
                IsGlobal()
                    ? tr("Are you sure you want to restore all settings to their default values?")
                    : tr("Are you sure you want to restore all settings to global defaults?\n"
                         "This will remove all game-specific overrides.");

            const auto reply = QMessageBox::question(this, tr("Restore Defaults"), message,
                                                     QMessageBox::Yes | QMessageBox::No);

            if (reply != QMessageBox::Yes)
                return;

            if (IsGlobal()) {
                // Snapshot before defaults
                const auto before = m_emu_settings->GetAllGameInstallDirs();
                m_emu_settings->SetDefaultValues();
                if (!m_emu_settings->Save()) {
                    QMessageBox::warning(this, tr("Error"), tr("Failed to save global settings."));
                }
                const auto after = m_emu_settings->GetAllGameInstallDirs();

                // Update UI to reflect defaults
                LoadValuesFromConfig();

                if (before != after) {
                    emit GameFoldersChanged();
                }
            } else {
                // For game-specific: restore to global settings
                if (m_original_settings) {
                    // Restore from backup
                    *m_emu_settings = *m_original_settings;

                    // Delete game-specific config file
                    if (!m_game_serial.empty()) {
                        const auto gamePath =
                            Common::FS::GetUserPath(Common::FS::PathType::CustomConfigs) /
                            (m_game_serial + ".json");
                        std::filesystem::remove(gamePath);
                    }

                    // Update UI
                    LoadValuesFromConfig();

                    QMessageBox::information(this, tr("Settings Restored"),
                                             tr("Game settings restored to global defaults."));
                }
            }
            Q_EMIT EmuSettingsApplied();
            return;
        }

        // CLOSE
        if (button == closeBtn) {
            close();
            LogUpdateLevels();
            Q_EMIT EmuSettingsApplied();
            return;
        }
    });

    ui->buttonBox->button(QDialogButtonBox::Save)->setText(tr("Save"));
    ui->buttonBox->button(QDialogButtonBox::Apply)->setText(tr("Apply"));
    ui->buttonBox->button(QDialogButtonBox::RestoreDefaults)->setText(tr("Restore Defaults"));
    ui->buttonBox->button(QDialogButtonBox::Close)->setText(tr("Close"));

    connect(ui->tabWidgetSettings, &QTabWidget::currentChanged, this,
            [this]() { ui->buttonBox->button(QDialogButtonBox::Close)->setFocus(); });
}

void SettingsDialog::PopulateComboBoxes() {
    // Console language - the language games run in, independent of the UI language.
    // Searchable, since the list is long.
    ui->consoleLanguageComboBox->addItems(consoleLanguageNames);
    auto* console_language_completer = new QCompleter(consoleLanguageNames, this);
    console_language_completer->setCaseSensitivity(Qt::CaseInsensitive);
    ui->consoleLanguageComboBox->setCompleter(console_language_completer);

    // Date and time
    ui->dateFormatComboBox->addItem(tr("YYYY/MM/DD"), 0);
    ui->dateFormatComboBox->addItem(tr("DD/MM/YYYY"), 1);
    ui->dateFormatComboBox->addItem(tr("MM/DD/YYYY"), 2);
    ui->timeFormatComboBox->addItem(tr("12-hour"), 0);
    ui->timeFormatComboBox->addItem(tr("24-hour"), 1);
    ui->timeZoneComboBox->addItem(tr("Same as this computer"), QString{});
    for (const QByteArray& id : QTimeZone::availableTimeZoneIds()) {
        // Only the cities, not the likes of "UTC+01:00" and "EST5EDT".
        if (id.contains('/') && !id.startsWith("Etc/")) {
            ui->timeZoneComboBox->addItem(QString::fromLatin1(id), QString::fromLatin1(id));
        }
    }
    ui->timeZoneComboBox->setEditable(true);
    ui->timeZoneComboBox->setInsertPolicy(QComboBox::NoInsert);
    ui->timeZoneComboBox->completer()->setCompletionMode(QCompleter::PopupCompletion);
    ui->timeZoneComboBox->completer()->setFilterMode(Qt::MatchContains);
    // Text that's not in the list isn't kept.
    connect(ui->timeZoneComboBox->lineEdit(), &QLineEdit::editingFinished, this, [this] {
        const int index = ui->timeZoneComboBox->findText(ui->timeZoneComboBox->currentText());
        if (index >= 0) {
            ui->timeZoneComboBox->setCurrentIndex(index);
        }
        ui->timeZoneComboBox->setEditText(
            ui->timeZoneComboBox->itemText(ui->timeZoneComboBox->currentIndex()));
    });

    // Trophies
    ui->trophySideComboBox->addItem(tr("Right"), "right");
    ui->trophySideComboBox->addItem(tr("Left"), "left");
    ui->trophySideComboBox->addItem(tr("Top"), "top");
    ui->trophySideComboBox->addItem(tr("Bottom"), "bottom");

    // Graphics
    ui->gpuComboBox->addItem(tr("Automatic"), -1);
    const QStringList gpus = GetVulkanDevices();
    for (int i = 0; i < gpus.size(); ++i) {
        ui->gpuComboBox->addItem(QStringLiteral("%1: %2").arg(QString::number(i), gpus[i]), i);
    }
    ui->fullScreenModeComboBox->addItem(tr("Borderless"), "Windowed");
    ui->fullScreenModeComboBox->addItem(tr("Exclusive"), "Fullscreen");
    ui->presentModeComboBox->addItem(tr("Mailbox"), "Mailbox");
    ui->presentModeComboBox->addItem(tr("Fifo (VSync)"), "Fifo");
    ui->presentModeComboBox->addItem(tr("Immediate"), "Immediate");
    ui->readbacksModeComboBox->addItem(tr("Disabled"), 0);
    ui->readbacksModeComboBox->addItem(tr("Relaxed"), 1);
    ui->readbacksModeComboBox->addItem(tr("Precise"), 2);

    // Audio
    ui->audioBackendComboBox->addItem("SDL", 0);
    ui->audioBackendComboBox->addItem("OpenAL", 1);
    const QStringList devices = GetAudioDevices(false);
    for (auto* combo_box : {ui->sdlMainDeviceComboBox, ui->sdlPadSpkDeviceComboBox,
                            ui->openalMainDeviceComboBox, ui->openalPadSpkDeviceComboBox}) {
        combo_box->addItem(tr("Default Device"), "Default Device");
        combo_box->addItem(tr("None"), "None");
        for (const QString& device : devices) {
            combo_box->addItem(device, device);
        }
    }
    const QStringList microphones = GetAudioDevices(true);
    for (auto* combo_box : {ui->sdlMicDeviceComboBox, ui->openalMicDeviceComboBox}) {
        combo_box->addItem(tr("Default Device"), "Default Device");
        combo_box->addItem(tr("None"), "None");
        for (const QString& device : microphones) {
            combo_box->addItem(device, device);
        }
    }
    // OpenAL can have other names for the devices than SDL.
    for (auto* combo_box : {ui->openalMainDeviceComboBox, ui->openalPadSpkDeviceComboBox,
                            ui->openalMicDeviceComboBox}) {
        combo_box->setEditable(true);
        combo_box->setInsertPolicy(QComboBox::NoInsert);
    }
    ui->openalHrtfComboBox->addItem(tr("Automatic"), 0);
    ui->openalHrtfComboBox->addItem(tr("On"), 1);
    ui->openalHrtfComboBox->addItem(tr("Off"), 2);
    ui->openalOutputModeComboBox->addItem(tr("Automatic"), 0);
    ui->openalOutputModeComboBox->addItem(tr("Stereo"), 1);
    ui->openalOutputModeComboBox->addItem(tr("Quadraphonic"), 2);
    ui->openalOutputModeComboBox->addItem(tr("5.1 Surround"), 3);
    ui->openalOutputModeComboBox->addItem(tr("7.1 Surround"), 4);

    // Input
    ui->cursorStateComboBox->addItem(tr("Never"), 0);
    ui->cursorStateComboBox->addItem(tr("When it doesn't move"), 1);
    ui->cursorStateComboBox->addItem(tr("Always"), 2);

    // Themes / stylesheets
    ui->themeComboBox->addItem(tr("Default"), GUI::DefaultStylesheet);
    ui->themeComboBox->addItem(tr("None"), GUI::NoStylesheet);
    for (const QString& style : QStyleFactory::keys()) {
        const QString display = GUI::NativeStylesheet + " (" + style + ")";
        ui->themeComboBox->addItem(display, display);
    }
    for (const QString& entry : m_gui_settings->GetStylesheetEntries()) {
        ui->themeComboBox->addItem(entry, entry);
    }
}

bool SettingsDialog::IsSettingOverrideable(const char* setting_key,
                                           const QString& setting_group) const {
    return m_emu_settings->IsOverrideable(setting_group.toStdString(), setting_key);
}

void SettingsDialog::MapUIControls() {
    m_uiSettingMap[ui->consoleLanguageComboBox] = {"console_language", "General"};
    m_uiSettingMap[ui->dateFormatComboBox] = {"date_format", "General"};
    m_uiSettingMap[ui->timeFormatComboBox] = {"time_format", "General"};
    m_uiSettingMap[ui->timeZoneComboBox] = {"time_zone", "General"};
    m_uiSettingMap[ui->summertimeAutoCheckBox] = {"summertime_auto", "General"};
    m_uiSettingMap[ui->trophyPopupDisabledCheckBox] = {"trophy_popup_disabled", "General"};
    m_uiSettingMap[ui->trophySideComboBox] = {"trophy_notification_side", "General"};
    m_uiSettingMap[ui->trophyDurationSpinBox] = {"trophy_notification_duration", "General"};
    m_uiSettingMap[ui->gpuComboBox] = {"gpu_id", "Vulkan"};
    m_uiSettingMap[ui->windowWidthSpinBox] = {"window_width", "GPU"};
    m_uiSettingMap[ui->windowHeightSpinBox] = {"window_height", "GPU"};
    m_uiSettingMap[ui->fullScreenCheckBox] = {"full_screen", "GPU"};
    m_uiSettingMap[ui->fullScreenModeComboBox] = {"full_screen_mode", "GPU"};
    m_uiSettingMap[ui->presentModeComboBox] = {"present_mode", "GPU"};
    m_uiSettingMap[ui->fpsCounterCheckBox] = {"show_fps_counter", "General"};
    m_uiSettingMap[ui->readbacksModeComboBox] = {"readbacks_mode", "GPU"};
    m_uiSettingMap[ui->readbackLinearImagesCheckBox] = {"readback_linear_images_enabled", "GPU"};
    m_uiSettingMap[ui->directMemoryAccessCheckBox] = {"direct_memory_access_enabled", "GPU"};
    m_uiSettingMap[ui->submitDrawIntervalSpinBox] = {"submit_draw_interval", "GPU"};
    m_uiSettingMap[ui->userfaultfdCheckBox] = {"userfaultfd", "GPU"};
    m_uiSettingMap[ui->pipelineCacheCheckBox] = {"pipeline_cache_enabled", "Vulkan"};
    m_uiSettingMap[ui->volumeSlider] = {"volume_slider", "General"};
    m_uiSettingMap[ui->audioBackendComboBox] = {"audio_backend", "Audio"};
    m_uiSettingMap[ui->sdlMicDeviceComboBox] = {"sdl_mic_device", "Audio"};
    m_uiSettingMap[ui->sdlMainDeviceComboBox] = {"sdl_main_output_device", "Audio"};
    m_uiSettingMap[ui->sdlPadSpkDeviceComboBox] = {"sdl_padSpk_output_device", "Audio"};
    m_uiSettingMap[ui->openalMainDeviceComboBox] = {"openal_main_output_device", "Audio"};
    m_uiSettingMap[ui->openalPadSpkDeviceComboBox] = {"openal_padSpk_output_device", "Audio"};
    m_uiSettingMap[ui->openalMicDeviceComboBox] = {"openal_mic_device", "Audio"};
    m_uiSettingMap[ui->openalHrtfComboBox] = {"openal_hrtf", "Audio"};
    m_uiSettingMap[ui->openalOutputModeComboBox] = {"openal_output_mode", "Audio"};
    m_uiSettingMap[ui->cursorStateComboBox] = {"cursor_state", "Input"};
    m_uiSettingMap[ui->cursorTimeoutSpinBox] = {"cursor_hide_timeout", "Input"};
    m_uiSettingMap[ui->circleEnterCheckBox] = {"is_circle_enter", "Input"};
    m_uiSettingMap[ui->vkValidationCheckBox] = {"vkvalidation_enabled", "Vulkan"};
    m_uiSettingMap[ui->vkCrashDiagnosticCheckBox] = {"vkcrash_diagnostic_enabled", "Vulkan"};
    m_uiSettingMap[ui->vkHostMarkersCheckBox] = {"vkhost_markers", "Vulkan"};
    m_uiSettingMap[ui->vkGuestMarkersCheckBox] = {"vkguest_markers", "Vulkan"};
    m_uiSettingMap[ui->dumpShadersCheckBox] = {"dump_shaders", "GPU"};
    m_uiSettingMap[ui->shaderCollectCheckBox] = {"shader_collect", "Debug"};
    m_uiSettingMap[ui->nullGpuCheckBox] = {"null_gpu", "GPU"};
    m_uiSettingMap[ui->logExceptionsCheckBox] = {"log_exceptions", "Debug"};
    m_uiSettingMap[ui->redzonePatchesCheckBox] = {"redzone_patches", "General"};
    m_uiSettingMap[ui->aslrCheckBox] = {"aslr", "Debug"};
    m_uiSettingMap[ui->aslrSeedSpinBox] = {"aslr_seed", "Debug"};
    m_uiSettingMap[ui->logAppendCheckBox] = {"append", "Log"};
    m_uiSettingMap[ui->enableLoggingCheckBox] = {"enable", "Log"};
    m_uiSettingMap[ui->logFilterLineEdit] = {"filter", "Log"};
    m_uiSettingMap[ui->logFlushLevelComboBox] = {"flush_level", "Log"};
    m_uiSettingMap[ui->logMaxSkipDurationLineEdit] = {"max_skip_duration", "Log"};
    m_uiSettingMap[ui->separateLogFilesCheckbox] = {"separate", "Log"};
    m_uiSettingMap[ui->logSizeLimitLineEdit] = {"size_limit", "Log"};
    m_uiSettingMap[ui->logSkipDuplicateCheckBox] = {"skip_duplicate", "Log"};
    m_uiSettingMap[ui->logSyncCheckBox] = {"sync", "Log"};
#ifdef _WIN32
    m_uiSettingMap[ui->logTypeComboBox] = {"type", "Log"};
#endif
}

void SettingsDialog::DisableNonOverrideableSettings() {
    if (m_game_serial.empty()) {
        // Global settings dialog - don't disable anything
        return;
    }

    // For game-specific settings dialog, disable non-overrideable controls
    for (auto it = m_uiSettingMap.begin(); it != m_uiSettingMap.end(); ++it) {
        QObject* control = it.key();
        const char* setting_key = it.value().first;
        const QString& setting_group = it.value().second;

        if (!IsSettingOverrideable(setting_key, setting_group)) {
            QWidget* widget = qobject_cast<QWidget*>(control);
            if (widget) {
                widget->setEnabled(false);
                widget->setToolTip(tr("This setting cannot be overridden per-game. "
                                      "Use global settings to change it."));

                // For checkboxes and comboboxes, also set visual cue
                QCheckBox* checkbox = qobject_cast<QCheckBox*>(control);
                if (checkbox) {
                    checkbox->setStyleSheet("QCheckBox:disabled { color: gray; }");
                }

                QComboBox* combo = qobject_cast<QComboBox*>(control);
                if (combo) {
                    combo->setStyleSheet("QComboBox:disabled { color: gray; }");
                }

                QSpinBox* spin = qobject_cast<QSpinBox*>(control);
                if (spin) {
                    spin->setStyleSheet("QSpinBox:disabled { color: gray; }");
                }

                QSlider* slider = qobject_cast<QSlider*>(control);
                if (slider) {
                    slider->setStyleSheet("QSlider:disabled { color: gray; }");
                }
            }
        }
    }

    // Special handling for controls not directly mapped
    // GUI-only controls (not in emulator settings)
    QList<QObject*> guiOnlyControls = {ui->playBGMCheckBox,
                                       ui->BGMVolumeSlider,
                                       ui->showBackgroundImageCheckBox,
                                       ui->backgroundImageOpacitySlider,
                                       ui->checkCompatibilityOnStartupCheckBox,
                                       ui->updateCompatibilityButton,
                                       ui->updaterCheckBox,
                                       ui->changelogCheckBox,
                                       ui->ScanDepthComboBox};

    for (QObject* control : guiOnlyControls) {
        QWidget* widget = qobject_cast<QWidget*>(control);
        if (widget) {
            widget->setEnabled(false);
            widget->setToolTip(tr("GUI-only settings cannot be overridden per-game. "
                                  "Use global settings to change them."));
        }
    }

    // Path controls (always global)
    QList<QObject*> pathControls = {ui->gameFoldersListWidget, ui->addFolderButton,
                                    ui->removeFolderButton,    ui->currentDLCFolder,
                                    ui->browseDLCButton,       ui->currentSysFwPath,
                                    ui->browseSysFwButton,     ui->gameFoldersGroupBox,
                                    ui->dlcFolderGroupBox,     ui->sysFwGroupBox};

    for (QObject* control : pathControls) {
        QWidget* widget = qobject_cast<QWidget*>(control);
        if (widget) {
            widget->setEnabled(false);
            widget->setToolTip(tr("Path settings cannot be overridden per-game. "
                                  "Use global settings to change them."));
        }
    }
}
