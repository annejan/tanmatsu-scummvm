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
#include "common/bufferedstream.h"

// Files are read through a buffer of this size. Some engines read a byte at
// a time, with an eos() check after each: Z-Vision's sound and packed
// pictures do. Without the buffer each of those is a call into the C
// library, which locks the FILE every time. That took about a third of the
// game core in Zork Nemesis (profile of 2026-12-09).
#define READ_BUFFER_SIZE 4096

namespace {

// Upstream's POSIX node, but its files are read through a buffer.
class TanmatsuFilesystemNode : public POSIXFilesystemNode {
public:
    explicit TanmatsuFilesystemNode(const Common::String& path) : POSIXFilesystemNode(path) {}
    explicit TanmatsuFilesystemNode(const POSIXFilesystemNode& node) : POSIXFilesystemNode(node) {}

    bool getChildren(AbstractFSList& list, ListMode mode, bool hidden) const override {
        // Upstream makes its children as POSIX nodes: make them ours.
        AbstractFSList plain;
        if (!POSIXFilesystemNode::getChildren(plain, mode, hidden)) {
            return false;
        }
        for (AbstractFSNode* node : plain) {
            list.push_back(new TanmatsuFilesystemNode(*static_cast<POSIXFilesystemNode*>(node)));
            delete node;
        }
        return true;
    }

    Common::SeekableReadStream* createReadStream() override {
        Common::SeekableReadStream* stream = POSIXFilesystemNode::createReadStream();
        if (stream == nullptr) {
            return nullptr;
        }
        return Common::wrapBufferedSeekableReadStream(stream, READ_BUFFER_SIZE, DisposeAfterUse::YES);
    }

protected:
    AbstractFSNode* makeNode(const Common::String& path) const override {
        return new TanmatsuFilesystemNode(path);
    }
};

}  // namespace

AbstractFSNode* TanmatsuFilesystemFactory::makeRootFileNode() const {
    return new TanmatsuFilesystemNode(Common::String(SCUMMVM_SD_MOUNT "/"));
}

AbstractFSNode* TanmatsuFilesystemFactory::makeCurrentDirectoryFileNode() const {
    return new TanmatsuFilesystemNode(Common::String(SCUMMVM_DIR));
}

AbstractFSNode* TanmatsuFilesystemFactory::makeFileNodePath(const Common::String& path) const {
    assert(!path.empty());
    return new TanmatsuFilesystemNode(path);
}
