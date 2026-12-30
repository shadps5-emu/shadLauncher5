// SPDX-FileCopyrightText: Copyright 2025-2026 shadLauncher4 Project
// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <QDialog>
#include <core/user_manager.h>

class GUISettings;
class IpcClient;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTabWidget;

// Users on the left, the selected user's settings in tabs on the right. Changes apply at once.
class UserManagerDialog : public QDialog {
    Q_OBJECT

public:
    UserManagerDialog(std::shared_ptr<GUISettings> gui_settings,
                      std::shared_ptr<IpcClient> ipc_client, bool is_game_running,
                      std::string running_serial, QWidget* parent = nullptr);

    void done(int result) override;

private:
    QWidget* CreateGeneralTab();
    QWidget* CreateControllerTab();
    QWidget* CreateAccessibilityTab();

    void ReloadList(s32 select_id);
    void ShowUser();
    s32 SelectedUserId() const;
    // Reloads users.json, applies the change to the selected user and saves.
    void EditUser(const std::function<void(User&)>& change);

    void OnUserCreate();
    void OnUserRemove();
    void OnUserSetDefault();
    void OnPortChosen(int index);
    void OnUserAssignDevice();
    void OnUserClearPinnedDevice();

    static QString DescribePinnedDevice(const User& user);
    void ReloadRunningGame();
    void NoteAppliesNextLaunch();

    std::shared_ptr<GUISettings> m_gui_settings;
    std::shared_ptr<IpcClient> m_ipc_client;
    bool m_game_running = false;
    std::string m_running_serial;

    QListWidget* m_list = nullptr;
    QTabWidget* m_tabs = nullptr;
    QPushButton* m_remove = nullptr;

    // General
    QLineEdit* m_name = nullptr;
    QLabel* m_id = nullptr;
    QComboBox* m_color = nullptr;
    QPushButton* m_set_default = nullptr;

    // Controller
    QComboBox* m_port = nullptr;
    QLabel* m_device = nullptr;
    QPushButton* m_clear_device = nullptr;

    // Accessibility
    QComboBox* m_vibration = nullptr;
    QComboBox* m_trigger = nullptr;
    std::array<QCheckBox*, 4> m_toggles{};
};
