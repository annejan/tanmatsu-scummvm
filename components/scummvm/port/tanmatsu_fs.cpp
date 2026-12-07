// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ScummVM's file layer on the badge: upstream's POSIX nodes, with the SD
// card as the root. ESP-IDF's VFS does not list its mount points under "/",
// so a file browser that starts at "/" would show nothing. The idea is from
// espressif/esp32-scummvm (backends/platform/esp32/main/posixesp-fs-factory.cpp).

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "tanmatsu_backend.h"

#include "backends/fs/posix/posix-fs.h"

AbstractFSNode* TanmatsuFilesystemFactory::makeRootFileNode() const {
    return new POSIXFilesystemNode(SCUMMVM_SD_MOUNT "/");
}

AbstractFSNode* TanmatsuFilesystemFactory::makeCurrentDirectoryFileNode() const {
    return new POSIXFilesystemNode(SCUMMVM_DIR);
}

AbstractFSNode* TanmatsuFilesystemFactory::makeFileNodePath(const Common::String& path) const {
    assert(!path.empty());
    return new POSIXFilesystemNode(path);
}
