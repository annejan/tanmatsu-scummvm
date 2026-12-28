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

#ifdef SCUMMVM_TEST
// Which bytes of a voice file a game reads, for the trace of a test run.
class TracedStream : public Common::SeekableReadStream {
public:
    TracedStream(Common::SeekableReadStream* stream, const Common::String& path) : _stream(stream), _path(path) {
        autorun_trace("%s opened", _path.c_str());
    }
    ~TracedStream() override {
        report();
        delete _stream;
    }
    uint32 read(void* data, uint32 size) override {
        const int64  at = _stream->pos();
        const uint32 n  = _stream->read(data, size);
        if (at != _end) {
            report();
            _start = at;
        }
        _end = at + n;
        return n;
    }
    bool  eos() const override { return _stream->eos(); }
    bool  err() const override { return _stream->err(); }
    void  clearErr() override { _stream->clearErr(); }
    int64 pos() const override { return _stream->pos(); }
    int64 size() const override { return _stream->size(); }
    bool  seek(int64 offset, int whence) override { return _stream->seek(offset, whence); }

private:
    void report() {
        if (_end > _start) {
            autorun_trace("%s: read bytes %ld to %ld", _path.c_str(), (long)_start, (long)_end);
        }
    }
    Common::SeekableReadStream* _stream;
    Common::String              _path;
    int64                       _start = 0, _end = 0;
};
#endif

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
#ifdef SCUMMVM_TEST
        if (getName().hasSuffixIgnoreCase(".vox")) {
            stream = new TracedStream(stream, getPath());
        }
#endif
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
