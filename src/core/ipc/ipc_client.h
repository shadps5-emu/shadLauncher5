// SPDX-FileCopyrightText: Copyright 2025-2026 shadPS4 Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>

#include <QColor>
#include <QFileInfo>
#include <QProcess>

#include "common/memory_patcher.h"

class IpcClient : public QObject {
    Q_OBJECT

signals:
    void LogEntrySent(QString entry, QColor textColor);
    // The emulator couldn't be started, or ended because of an error. The user didn't stop it.
    void EmulatorFailed(QString reason);

public:
    explicit IpcClient(QObject* parent = nullptr);
    void startEmulator(const QFileInfo& exe, const QStringList& args,
                       const QString& workDir = QString(), bool disable_ipc = false);
    void startGame();
    void pauseGame();
    void resumeGame();
    void stopEmulator();
    void restartEmulator();
    void toggleFullscreen();
    void adjustVol(int volume, bool game_specific);
    void reloadInputs(std::string config);
    void sendMemoryPatches(std::string modNameStr, std::string offsetStr, std::string valueStr,
                           std::string targetStr, std::string sizeStr, bool isOffset,
                           bool littleEndian,
                           MemoryPatcher::PatchMask patchMask = MemoryPatcher::PatchMask::None,
                           int maskOffset = 0);
    std::function<void()> gameClosedFunc;
    std::function<void()> startGameFunc;
    std::function<void()> restartEmulatorFunc;

    enum ParsingState { normal, args_counter, args };
    std::vector<std::string> parsedArgs;
    std::unordered_map<std::string, bool> supportedCapabilities{
        {"memory_patch", false},
        {"emu_control", false},
    };

private:
    void onStderr();
    void onStdout();
    // Emits every complete line in stdoutBuffer; with final set, also the unterminated rest.
    void emitStdoutLines(bool final);
    void onProcessClosed();
    // Why the emulator failed, or empty when it ended as it should.
    QString failureReason() const;
    void writeLine(const QString& text);

    QProcess* process = nullptr;
    QByteArray buffer;       // stderr, until a full line has arrived
    QByteArray stdoutBuffer; // stdout, until a full line has arrived
    QString errorText;       // why the emulator says that it ended
    bool pendingRestart = false;
    bool stopRequested = false;

    ParsingState parsingState = ParsingState::normal;
    int argsCounter = 0;
};