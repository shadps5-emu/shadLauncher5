// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QStringList>

// The names of the Vulkan devices, in the order of shadPS5's gpu_id. Empty without Vulkan. They're
// looked up once.
const QStringList& GetVulkanDevices();
