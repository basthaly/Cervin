// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <vector>

class QWidget;

namespace VkDeviceInfo {
class Record;
}

namespace ExportLog {

/// Writes one zip that players can post in a Discord issue: this session's log, the previous
/// one, and a short summary of the PC, the build and the settings that matter for support. The
/// Windows user name and PC name are removed from everything. The folder is asked once (then
/// kept in export-log.ini); a small window shows the zip as a tile to drag into another program,
/// with Copy, Show in folder and Change folder.
void Export(QWidget* parent, const std::vector<VkDeviceInfo::Record>& vk_device_records);

} // namespace ExportLog
