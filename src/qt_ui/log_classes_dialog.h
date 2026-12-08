// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QDialog>
#include <QStringList>

class QComboBox;
class QTableWidget;

// Builds a log filter ("*:info Core.Linker:debug ...") from a per-class level table.
class LogClassesDialog : public QDialog {
    Q_OBJECT

public:
    explicit LogClassesDialog(const QString& current_filter, QWidget* parent = nullptr);

signals:
    void FilterChosen(const QString& filter);

private:
    QComboBox* MakeLevelCombo();
    void LoadFilter(const QString& filter);
    void ApplyRecommended();
    void ClearAll();
    QString BuildFilter() const;

    QComboBox* m_default_level = nullptr;
    QTableWidget* m_table = nullptr;
    // Filter tokens the table can't show (unknown class or level, typos). Kept as they are.
    QStringList m_extra_tokens;
};
