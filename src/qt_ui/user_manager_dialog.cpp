// SPDX-FileCopyrightText: Copyright 2025-2026 shadLauncher4 Project
// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <QtWidgets>
#include <common/path_util.h>
#include <core/user_settings.h>
#include "core/ipc/ipc_client.h"
#include "gamepad_selector.h"
#include "gui_settings.h"
#include "user_manager_dialog.h"

namespace {

const QString NamePattern = QStringLiteral("^[A-Za-z0-9_-]{3,16}$");

struct Toggle {
    const char* label;
    s32 UserAccessibility::* value;
};

const std::array<Toggle, 4> Toggles{{
    {QT_TRANSLATE_NOOP("UserManagerDialog", "Chat transcription"),
     &UserAccessibility::chat_transcription},
    {QT_TRANSLATE_NOOP("UserManagerDialog", "Press and hold delay"),
     &UserAccessibility::press_and_hold_delay},
    {QT_TRANSLATE_NOOP("UserManagerDialog", "Zoom"), &UserAccessibility::zoom_enabled},
    {QT_TRANSLATE_NOOP("UserManagerDialog", "Zoom follows focus"),
     &UserAccessibility::zoom_follow_focus},
}};

QIcon ColorIcon(u32 color) {
    static const std::array<QColor, 4> colors{Qt::blue, Qt::red, Qt::green, Qt::magenta};
    QPixmap pixmap(16, 16);
    pixmap.fill(color >= 1 && color <= colors.size() ? colors[color - 1] : QColor(Qt::gray));
    return QIcon(pixmap);
}

} // namespace

UserManagerDialog::UserManagerDialog(std::shared_ptr<GUISettings> gui_settings,
                                     std::shared_ptr<IpcClient> ipc_client, bool is_game_running,
                                     std::string running_serial, QWidget* parent)
    : QDialog(parent), m_gui_settings(std::move(gui_settings)), m_ipc_client(std::move(ipc_client)),
      m_game_running(is_game_running), m_running_serial(std::move(running_serial)) {
    setWindowTitle(tr("User Manager"));
    setMinimumSize(QSize(700, 400));
    setModal(true);

    m_list = new QListWidget(this);
    m_list->setFixedWidth(220);
    auto* add = new QPushButton(tr("&Add"), this);
    add->setAutoDefault(false);
    m_remove = new QPushButton(tr("&Delete"), this);
    m_remove->setAutoDefault(false);

    auto* list_buttons = new QHBoxLayout();
    list_buttons->addWidget(add);
    list_buttons->addWidget(m_remove);
    auto* left = new QVBoxLayout();
    left->addWidget(m_list);
    left->addLayout(list_buttons);

    m_tabs = new QTabWidget(this);
    m_tabs->addTab(CreateGeneralTab(), tr("General"));
    m_tabs->addTab(CreateControllerTab(), tr("Controller"));
    m_tabs->addTab(CreateAccessibilityTab(), tr("Accessibility"));

    auto* top = new QHBoxLayout();
    top->addLayout(left);
    top->addWidget(m_tabs, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->button(QDialogButtonBox::Close)->setAutoDefault(false);
    auto* main = new QVBoxLayout(this);
    main->addLayout(top);
    main->addWidget(buttons);

    connect(add, &QPushButton::clicked, this, &UserManagerDialog::OnUserCreate);
    connect(m_remove, &QPushButton::clicked, this, &UserManagerDialog::OnUserRemove);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_list, &QListWidget::currentRowChanged, this, &UserManagerDialog::ShowUser);

    UserSettings.Load();
    ReloadList(UserManagement.GetDefaultUser().user_id);
    if (!UserSettings.IsReadable()) {
        auto* warning = new QLabel(tr("users.json can't be read, so users can't be changed. "
                                      "Fix or remove the file."),
                                   this);
        warning->setWordWrap(true);
        main->insertWidget(0, warning);
        m_list->setEnabled(false);
        m_tabs->setEnabled(false);
        add->setEnabled(false);
        m_remove->setEnabled(false);
    }
    restoreGeometry(m_gui_settings->GetValue(GUI::user_manager_geometry).toByteArray());
}

QWidget* UserManagerDialog::CreateGeneralTab() {
    auto* tab = new QWidget(this);
    auto* form = new QFormLayout(tab);

    m_name = new QLineEdit(tab);
    m_name->setValidator(new QRegularExpressionValidator(QRegularExpression(NamePattern), m_name));
    m_id = new QLabel(tab);
    m_id->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_color = new QComboBox(tab);
    const std::array<QString, 4> colors{tr("Blue"), tr("Red"), tr("Green"), tr("Pink")};
    for (u32 i = 0; i < colors.size(); ++i) {
        m_color->addItem(ColorIcon(i + 1), colors[i]);
    }
    m_set_default = new QPushButton(tr("&Set as Default User"), tab);
    m_set_default->setAutoDefault(false);
    auto* open_dir = new QPushButton(tr("&Open User Directory"), tab);
    open_dir->setAutoDefault(false);

    form->addRow(tr("Name:"), m_name);
    form->addRow(tr("User ID:"), m_id);
    form->addRow(tr("Color:"), m_color);
    form->addRow(m_set_default);
    form->addRow(open_dir);

    connect(m_name, &QLineEdit::editingFinished, this, [this] {
        if (!m_name->isModified()) {
            return;
        }
        m_name->setModified(false);
        const std::string name = m_name->text().toStdString();
        EditUser([&](User& u) { u.user_name = name; });
    });
    connect(m_color, &QComboBox::activated, this,
            [this](int index) { EditUser([index](User& u) { u.user_color = index + 1; }); });
    connect(m_set_default, &QPushButton::clicked, this, &UserManagerDialog::OnUserSetDefault);
    connect(open_dir, &QPushButton::clicked, this, [this] {
        QString path;
        Common::FS::PathToQString(path, UserManager::GetHomeDir(SelectedUserId()));
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    });
    return tab;
}

QWidget* UserManagerDialog::CreateControllerTab() {
    auto* tab = new QWidget(this);
    auto* form = new QFormLayout(tab);

    m_port = new QComboBox(tab);
    m_port->addItem(tr("None"), -1);
    for (int port = 1; port <= 4; ++port) {
        m_port->addItem(QString::number(port), port);
    }
    m_device = new QLabel(tab);
    m_device->setWordWrap(true);
    auto* assign = new QPushButton(tr("&Assign Device"), tab);
    assign->setAutoDefault(false);
    m_clear_device = new QPushButton(tr("&Unassign Device"), tab);
    m_clear_device->setAutoDefault(false);

    form->addRow(tr("Controller port:"), m_port);
    form->addRow(tr("Assigned device:"), m_device);
    form->addRow(assign);
    form->addRow(m_clear_device);

    connect(m_port, &QComboBox::activated, this, &UserManagerDialog::OnPortChosen);
    connect(assign, &QPushButton::clicked, this, &UserManagerDialog::OnUserAssignDevice);
    connect(m_clear_device, &QPushButton::clicked, this,
            &UserManagerDialog::OnUserClearPinnedDevice);
    return tab;
}

QWidget* UserManagerDialog::CreateAccessibilityTab() {
    auto* tab = new QWidget(this);
    auto* form = new QFormLayout(tab);

    const auto intensity = [&](const QString& label, s32 UserAccessibility::* value) {
        auto* combo = new QComboBox(tab);
        // In the order of the values: 0 off, 1 strong, 2 medium, 3 weak
        combo->addItems({tr("Off"), tr("Strong"), tr("Medium"), tr("Weak")});
        form->addRow(label, combo);
        connect(combo, &QComboBox::activated, this, [this, value](int index) {
            EditUser([=](User& u) { u.accessibility.*value = index; });
        });
        return combo;
    };
    m_vibration = intensity(tr("Vibration:"), &UserAccessibility::vibration);
    m_trigger = intensity(tr("Trigger effect:"), &UserAccessibility::trigger_effect);

    for (size_t i = 0; i < Toggles.size(); ++i) {
        m_toggles[i] = new QCheckBox(tr(Toggles[i].label), tab);
        form->addRow(m_toggles[i]);
        connect(m_toggles[i], &QCheckBox::clicked, this, [this, i](bool checked) {
            EditUser([=](User& u) { u.accessibility.*Toggles[i].value = checked ? 1 : 0; });
        });
    }
    return tab;
}

void UserManagerDialog::ReloadList(s32 select_id) {
    const QSignalBlocker blocker(m_list);
    m_list->clear();
    const s32 default_id = UserManagement.GetDefaultUser().user_id;
    for (const auto& user : UserManagement.GetAllUsers()) {
        auto* item = new QListWidgetItem(ColorIcon(user.user_color),
                                         QString::fromStdString(user.user_name), m_list);
        item->setData(Qt::UserRole, user.user_id);
        if (user.user_id == default_id) {
            QFont font = item->font();
            font.setBold(true);
            item->setFont(font);
            item->setToolTip(tr("Default user"));
        }
        if (user.user_id == select_id) {
            m_list->setCurrentItem(item);
        }
    }
    if (m_list->currentRow() < 0) {
        m_list->setCurrentRow(0);
    }
    ShowUser();
}

s32 UserManagerDialog::SelectedUserId() const {
    const auto* item = m_list->currentItem();
    return item != nullptr ? item->data(Qt::UserRole).toInt() : -1;
}

void UserManagerDialog::ShowUser() {
    const User* user = UserManagement.GetUserByID(SelectedUserId());
    m_tabs->setEnabled(user != nullptr);
    m_remove->setEnabled(false);
    if (user == nullptr) {
        return;
    }
    const bool is_default = user->user_id == UserManagement.GetDefaultUser().user_id;
    // A running game has its users' folders open
    m_remove->setEnabled(!is_default && !m_game_running);

    m_name->setText(QString::fromStdString(user->user_name));
    m_id->setText(QStringLiteral("%1").arg(user->user_id, 8, 16, QLatin1Char('0')));
    m_color->setCurrentIndex(static_cast<int>(user->user_color) - 1);
    m_set_default->setEnabled(!is_default);

    // The default user is the one on port 1: it moves by making another user the default.
    m_port->setCurrentIndex(std::max(0, m_port->findData(user->player_index)));
    m_port->setEnabled(!is_default);
    const QString device = DescribePinnedDevice(*user);
    m_device->setText(device.isEmpty() ? tr("None") : device);
    m_clear_device->setEnabled(!device.isEmpty());

    m_vibration->setCurrentIndex(user->accessibility.vibration);
    m_trigger->setCurrentIndex(user->accessibility.trigger_effect);
    for (size_t i = 0; i < Toggles.size(); ++i) {
        m_toggles[i]->setChecked(user->accessibility.*Toggles[i].value != 0);
    }
}

void UserManagerDialog::EditUser(const std::function<void(User&)>& change) {
    const s32 id = SelectedUserId();
    UserSettings.Load();
    if (User* user = UserManagement.GetUserByID(id)) {
        change(*user);
        UserManagement.Save();
    }
    // Only the list entry changes: rebuilding the list here would drop a click that moved the
    // selection while the name was being edited.
    const User* user = UserManagement.GetUserByID(id);
    for (int i = 0; user != nullptr && i < m_list->count(); ++i) {
        auto* item = m_list->item(i);
        if (item->data(Qt::UserRole).toInt() == id) {
            item->setText(QString::fromStdString(user->user_name));
            item->setIcon(ColorIcon(user->user_color));
        }
    }
    ShowUser();
}

void UserManagerDialog::OnUserCreate() {
    UserSettings.Load();
    const auto& users = UserManagement.GetAllUsers();
    if (users.size() >= MAX_REGISTERED_USERS) {
        QMessageBox::warning(this, tr("Error"), tr("Cannot add more users."));
        return;
    }

    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Create New User"),
                                               tr("Username (3–16 chars, letters, numbers, _, -)"),
                                               QLineEdit::Normal, {}, &ok);
    if (!ok) {
        return;
    }
    if (!QRegularExpression(NamePattern).match(name).hasMatch()) {
        QMessageBox::warning(this, tr("Invalid Username"),
                             tr("Username must be 3–16 chars and valid."));
        return;
    }

    User user;
    user.user_id = USER_ID_FIRST;
    while (UserManagement.GetUserByID(user.user_id) != nullptr) {
        ++user.user_id;
    }
    user.user_name = name.toStdString();
    user.player_index = -1;
    UserManagement.AddUser(user);
    ReloadList(user.user_id);
}

void UserManagerDialog::OnUserRemove() {
    const s32 id = SelectedUserId();
    UserSettings.Load();
    const User* user = UserManagement.GetUserByID(id);
    if (user == nullptr || !UserSettings.IsReadable()) {
        return;
    }
    if (QMessageBox::question(this, tr("Delete Confirmation"),
                              tr("Delete %1, with its save data and trophies?")
                                  .arg(QString::fromStdString(user->user_name)),
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) == QMessageBox::Yes) {
        UserManagement.RemoveUser(id);
        ReloadList(UserManagement.GetDefaultUser().user_id);
    }
}

void UserManagerDialog::OnUserSetDefault() {
    const s32 id = SelectedUserId();
    UserSettings.Load();
    UserManagement.SetDefaultUser(id);
    ReloadList(id);
    NoteAppliesNextLaunch(); // the default user is the one on port 1
}

void UserManagerDialog::OnPortChosen(int index) {
    const s32 id = SelectedUserId();
    const int port = m_port->itemData(index).toInt();
    UserSettings.Load();
    // Port 1 makes this user the default one.
    UserManagement.SetControllerPort(id, port);
    ReloadList(id);
    NoteAppliesNextLaunch();
}

QString UserManagerDialog::DescribePinnedDevice(const User& user) {
    if (user.device_guid.empty()) {
        return {};
    }
    if (user.device_guid == "keyboard") {
        return tr("Keyboard");
    }
    const QString guid = QString::fromStdString(user.device_guid).right(16);
    if (!user.device_serial.empty()) {
        return tr("%1 (serial %2)").arg(guid, QString::fromStdString(user.device_serial));
    }
    if (!user.device_path.empty()) {
        return tr("%1 (path %2)").arg(guid, QString::fromStdString(user.device_path));
    }
    return guid;
}

void UserManagerDialog::OnUserAssignDevice() {
    UserSettings.Load();
    const s32 user_id = SelectedUserId();
    if (user_id < 0) {
        return;
    }
    User* user = UserManagement.GetUserByID(user_id);
    if (user == nullptr) {
        return;
    }

    if (user->player_index < 1 || user->player_index > 4) {
        QMessageBox::information(this, tr("Assign Device"),
                                 tr("%1 has no controller port. Set a controller port first.")
                                     .arg(QString::fromStdString(user->user_name)));
        return;
    }

    QDialog picker(this);
    picker.setWindowTitle(tr("Assign Device to %1").arg(QString::fromStdString(user->user_name)));
    auto* layout = new QVBoxLayout(&picker);

    auto* keyboard_radio = new QRadioButton(tr("Keyboard"), &picker);
    auto* pad_radio = new QRadioButton(tr("Controller:"), &picker);
    pad_radio->setChecked(true);
    auto* selector = new GamepadSelector(&picker);

    layout->addWidget(
        new QLabel(tr("Which device should drive port %1?").arg(user->player_index), &picker));
    layout->addWidget(pad_radio);
    layout->addWidget(selector);
    layout->addWidget(keyboard_radio);

    auto* note = new QLabel(&picker);
    note->setWordWrap(true);
    layout->addWidget(note);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &picker);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &picker, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &picker, &QDialog::reject);

    const auto refresh_note = [&] {
        const bool pad = pad_radio->isChecked();
        selector->setEnabled(pad);
        if (!pad) {
            note->clear();
            buttons->button(QDialogButtonBox::Ok)->setEnabled(true);
            return;
        }
        buttons->button(QDialogButtonBox::Ok)->setEnabled(selector->HasGamepad());
        if (!selector->HasGamepad()) {
            note->setText(tr("No controller is connected."));
        } else if (selector->SelectionIsAmbiguous()) {
            note->setText(tr("This controller reports no serial number or path, so another "
                             "controller of the same model will also match."));
        } else {
            note->clear();
        }
    };
    connect(pad_radio, &QRadioButton::toggled, &picker, refresh_note);
    connect(selector, &GamepadSelector::SelectionChanged, &picker, refresh_note);
    refresh_note();

    if (picker.exec() != QDialog::Accepted) {
        return;
    }

    std::string guid;
    std::string serial;
    std::string path;
    if (keyboard_radio->isChecked()) {
        guid = "keyboard";
    } else {
        guid = selector->SelectedGuid().toStdString();
        serial = selector->SelectedSerial().toStdString();
        path = selector->SelectedPath().toStdString();
    }
    if (guid.empty()) {
        return;
    }

    // One device, one port: warn before quietly taking it off someone else.
    for (const auto& other : UserManagement.GetAllUsers()) {
        if (other.user_id != user_id && UserManager::IsSameDevice(other, guid, serial, path)) {
            if (QMessageBox::question(this, tr("Assign Device"),
                                      tr("That device is assigned to %1. Move it to %2?")
                                          .arg(QString::fromStdString(other.user_name),
                                               QString::fromStdString(user->user_name)),
                                      QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {
                return;
            }
            break;
        }
    }

    UserManagement.SetPinnedDevice(user_id, guid, serial, path);
    ShowUser();
    ReloadRunningGame();
}

void UserManagerDialog::OnUserClearPinnedDevice() {
    UserSettings.Load();
    const s32 user_id = SelectedUserId();
    if (user_id < 0) {
        return;
    }
    const User* user = UserManagement.GetUserByID(user_id);
    if (user == nullptr || DescribePinnedDevice(*user).isEmpty()) {
        return;
    }

    if (QMessageBox::question(
            this, tr("Unassign Device"),
            tr("Unassign %1 from %2's port?\n\nControllers will fill the port in the order "
               "they connect.")
                .arg(DescribePinnedDevice(*user), QString::fromStdString(user->user_name)),
            QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    UserManagement.ClearPinnedDevice(user_id);
    ShowUser();
    ReloadRunningGame();
}

void UserManagerDialog::ReloadRunningGame() {
    if (m_ipc_client && m_game_running) {
        m_ipc_client->reloadInputs(m_running_serial);
    }
}

void UserManagerDialog::NoteAppliesNextLaunch() {
    if (m_game_running) {
        QMessageBox::information(this, tr("Set Controller Port"),
                                 tr("The running game keeps its current ports. This change "
                                    "applies the next time a game starts."));
    }
}

void UserManagerDialog::done(int result) {
    m_gui_settings->SetValue(GUI::user_manager_geometry, saveGeometry());
    QDialog::done(result);
}
