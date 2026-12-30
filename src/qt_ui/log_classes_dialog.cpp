// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "log_classes_dialog.h"

#include <iterator>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {

struct LogClassInfo {
    const char* name; // Exact name shadPS5 matches in the filter.
    const char* description;
    bool recommended; // Worth raising to debug when troubleshooting.
};

// Mirrors Common::Log::Class / NameOf() in shadPS5 (src/common/logging/classes.{h,cpp}).
// Keep in sync when shadPS5 adds or renames a class: a class missing here can still be filtered
// by typing it in the Log Filter field, it just has no row. The filter matches names exactly, so
// "Kernel" does not cover "Kernel.Fs".
constexpr LogClassInfo kClasses[] = {
    {"Log", "The log system itself", false},
    {"Common", "Library routines", false},
    {"Common.Memory", "Memory mapping and memory checks", false},
    {"Common.Filesystem", "File system", false},
    {"Core", "LLE emulation core", false},
    {"Core.Linker", "Module loader", true},
    {"Config", "Emulator configuration and command line", false},
    {"Debug", "Debugging tools", false},
    {"Frontend", "Emulator window", false},
    {"ImGui", "Emulator overlay (Dear ImGui)", false},
    {"Input", "Input emulation", false},
    {"Kernel", "HLE kernel", true},
    {"Kernel.Event", "Kernel events", false},
    {"Kernel.Fs", "Kernel file system", true},
    {"Kernel.Vmm", "Kernel virtual memory", true},
    {"Lib.Agc", "libSceAgc", true},
    {"Lib.Ajm", "libSceAjm", false},
    {"Lib.AppContent", "libSceAppContent", false},
    {"Lib.AudioIn", "libSceAudioIn", false},
    {"Lib.AudioOut", "libSceAudioOut", false},
    {"Lib.CommonDialog", "libSceCommonDialog", false},
    {"Lib.Kernel", "libKernel", true},
    {"Lib.LibcInternal", "libSceLibcInternal", false},
    {"Lib.MsgDialog", "libSceMsgDialog", false},
    {"Lib.Net", "libSceNet", false},
    {"Lib.NetCtl", "libSceNetCtl", false},
    {"Lib.NpEntitlementAccess", "libSceNpEntitlementAccess", false},
    {"Lib.NpGameIntent", "libSceNpGameIntent", false},
    {"Lib.NpManager", "libSceNpManager", false},
    {"Lib.NpTrophy2", "libSceNpTrophy2", false},
    {"Lib.NpUds", "libSceNpUniversalDataSystem", false},
    {"Lib.Pad", "libScePad", false},
    {"Lib.SaveData", "libSceSaveData", false},
    {"Lib.SaveDataDialog", "libSceSaveDataDialog", false},
    {"Lib.SysModule", "libSceSysmodule", false},
    {"Lib.SystemService", "libSceSystemService", false},
    {"Lib.UserService", "libSceUserService", false},
    {"Lib.Vdec2", "libSceVideodec2", false},
    {"Lib.VideoOut", "libSceVideoOut", false},
    {"Loader", "ROM loader", true},
    {"Render", "Video core", false},
    {"Render.Vulkan", "Vulkan backend", false},
    {"Render.Recompiler", "Shader recompiler", false},
    {"Tty", "Debug output from the emulated game", true},
};

// Levels accepted by the emulator's filter (spdlog names), in severity order.
const QStringList kLevels = {"trace", "debug", "info", "warning", "error", "critical", "off"};

constexpr int kNameCol = 0;
constexpr int kLevelCol = 1;
constexpr int kDescCol = 2;

} // namespace

LogClassesDialog::LogClassesDialog(const QString& current_filter, QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(tr("Recommended Log Classes"));
    resize(640, 620);

    auto* root = new QVBoxLayout(this);
    root->addWidget(new QLabel(tr("Pick a level per class. Bold classes are the ones usually "
                                  "worth raising to debug when troubleshooting. Classes left "
                                  "unset use the default level."),
                               this));

    auto* default_row = new QHBoxLayout();
    default_row->addWidget(new QLabel(tr("Default level (*):"), this));
    m_default_level = MakeLevelCombo();
    default_row->addWidget(m_default_level);
    default_row->addStretch();
    root->addLayout(default_row);

    m_table = new QTableWidget(static_cast<int>(std::size(kClasses)), 3, this);
    m_table->setHorizontalHeaderLabels({tr("Class"), tr("Level"), tr("Description")});
    m_table->horizontalHeader()->setSectionResizeMode(kNameCol, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(kLevelCol, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);

    for (int row = 0; row < m_table->rowCount(); ++row) {
        const auto& info = kClasses[row];
        auto* name = new QTableWidgetItem(QString::fromLatin1(info.name));
        if (info.recommended) {
            QFont f = name->font();
            f.setBold(true);
            name->setFont(f);
        }
        m_table->setItem(row, kNameCol, name);
        m_table->setCellWidget(row, kLevelCol, MakeLevelCombo());
        m_table->setItem(row, kDescCol, new QTableWidgetItem(tr(info.description)));
    }
    root->addWidget(m_table);

    auto* buttons = new QHBoxLayout();
    auto* recommended_btn = new QPushButton(tr("Set Recommended to Debug"), this);
    auto* clear_btn = new QPushButton(tr("Clear"), this);
    buttons->addWidget(recommended_btn);
    buttons->addWidget(clear_btn);
    buttons->addStretch();
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->addWidget(box);
    root->addLayout(buttons);

    connect(recommended_btn, &QPushButton::clicked, this, [this] { ApplyRecommended(); });
    connect(clear_btn, &QPushButton::clicked, this, [this] { ClearAll(); });
    connect(box, &QDialogButtonBox::accepted, this, [this] {
        emit FilterChosen(BuildFilter());
        accept();
    });
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);

    LoadFilter(current_filter);
}

QComboBox* LogClassesDialog::MakeLevelCombo() {
    auto* combo = new QComboBox(this);
    combo->addItem(tr("(not set)"), QString());
    for (const auto& level : kLevels) {
        combo->addItem(level, level);
    }
    return combo;
}

void LogClassesDialog::LoadFilter(const QString& filter) {
    ClearAll();
    m_extra_tokens.clear();
    for (const auto& token : filter.split(' ', Qt::SkipEmptyParts)) {
        const auto parts = token.split(':');
        if (parts.size() != 2 || !kLevels.contains(parts[1])) {
            m_extra_tokens << token;
            continue;
        }
        if (parts[0].startsWith('*')) {
            m_default_level->setCurrentIndex(m_default_level->findData(parts[1]));
            continue;
        }
        bool matched = false;
        for (int row = 0; row < m_table->rowCount(); ++row) {
            if (m_table->item(row, kNameCol)->text() == parts[0]) {
                auto* combo = qobject_cast<QComboBox*>(m_table->cellWidget(row, kLevelCol));
                combo->setCurrentIndex(combo->findData(parts[1]));
                matched = true;
            }
        }
        if (!matched) {
            m_extra_tokens << token; // A class this list doesn't have yet.
        }
    }
}

void LogClassesDialog::ApplyRecommended() {
    for (int row = 0; row < m_table->rowCount(); ++row) {
        if (!kClasses[row].recommended) {
            continue;
        }
        auto* combo = qobject_cast<QComboBox*>(m_table->cellWidget(row, kLevelCol));
        combo->setCurrentIndex(combo->findData(QStringLiteral("debug")));
    }
}

void LogClassesDialog::ClearAll() {
    m_default_level->setCurrentIndex(0);
    for (int row = 0; row < m_table->rowCount(); ++row) {
        qobject_cast<QComboBox*>(m_table->cellWidget(row, kLevelCol))->setCurrentIndex(0);
    }
}

QString LogClassesDialog::BuildFilter() const {
    QStringList tokens;
    const QString default_level = m_default_level->currentData().toString();
    if (!default_level.isEmpty()) {
        tokens << QStringLiteral("*:") + default_level;
    }
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const auto* combo = qobject_cast<QComboBox*>(m_table->cellWidget(row, kLevelCol));
        const QString level = combo->currentData().toString();
        if (!level.isEmpty()) {
            tokens << m_table->item(row, kNameCol)->text() + ':' + level;
        }
    }
    tokens << m_extra_tokens;
    return tokens.join(' ');
}
