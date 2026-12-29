// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The part of Ultima VIII's engine that keeps its pictures small enough for
// the badge. Upstream reads a shape with all its frames when the first of them
// is drawn, and keeps it until the engine stops: the shapes of Crusader: No
// Remorse are 68 MB that way, those of No Regret 84 MB, and the hero alone,
// with 3960 frames, is 6 MB. Here a shape of the main archive starts with the
// table of its frames only. Each frame is read when it is first asked for, and
// the ones not drawn for the longest time go when they are over the budget.
//
// CMakeLists.txt puts this at the end of a copy of
// engines/ultima/ultima8/gfx/shape.cpp, inside its namespaces.

namespace {

// The pictures on one screen are about 1 to 2 MB.
constexpr uint32 kFrameBudget = 5 * 1024 * 1024;
// A shape that is not larger is read at once: one read of the card, not two.
constexpr uint32 kWholeShape = 16 * 1024;
// A frame drawn in the last so many paints always stays.
constexpr uint32 kKeepPaints = 8;

uint32 s_frameBytes = 0;
uint32 s_paint      = 0;

uint32 frame_bytes(const ShapeFrame *frame) {
	return (uint32)frame->_width * frame->_height + sizeof(ShapeFrame) + 32;
}

} // namespace

struct Shape::LazyFrames {
	ShapeArchive             *archive;
	const ConvertShapeFormat *format;
	Common::Array<uint32>     offset, size, used;
	LazyFrames               *next, *prev;
	Shape                    *shape;

	static LazyFrames *first;
};

Shape::LazyFrames *Shape::LazyFrames::first = nullptr;

// Part of an object. nullptr when it is not in the file as a whole.
uint8 *FlexFile::getPart(uint32 index, uint32 offset, uint32 size) {
	if (index >= _entries.size() || size == 0 || offset > _entries[index]._size || size > _entries[index]._size - offset)
		return nullptr;
	uint8 *part = new uint8[size];
	_rs->seek(_entries[index]._offset + offset);
	if (_rs->read(part, size) != size) {
		delete[] part;
		return nullptr;
	}
	return part;
}

uint8 *Archive::getRawPart(uint32 index, uint32 offset, uint32 size) {
	FlexFile *f = findArchiveFile(index);
	return f ? f->getPart(index, offset, size) : nullptr;
}

// No frames when the format is not one of the two with a table of frames: the
// archive then reads the shape in upstream's way.
Shape::Shape(ShapeArchive *archive, const ConvertShapeFormat *format, const uint16 flexId, const uint32 shapenum)
	: _palette(nullptr), _flexId(flexId), _shapeNum(shapenum) {
	const bool crusader = format == &CrusaderShapeFormat;
	if (!crusader && format != &U8ShapeFormat && format != &U82DShapeFormat)
		return;

	const uint32 total = archive->getRawSize(shapenum);
	const uint32 head  = 6, entry = crusader ? 8 : 6;
	uint32       have  = MIN(total, kWholeShape);
	uint8       *data  = have >= head ? archive->getRawPart(shapenum, 0, have) : nullptr;
	if (data == nullptr)
		return;
	const uint32 count = READ_LE_UINT16(data + 4);
	const uint32 table = head + count * entry;
	if (count == 0 || table > total) {
		delete[] data;
		return;
	}
	if (table > have) {
		delete[] data;
		have = table;
		data = archive->getRawPart(shapenum, 0, have);
		if (data == nullptr)
			return;
	}

	_lazy          = new LazyFrames();
	_lazy->archive = archive;
	_lazy->format  = format;
	_lazy->shape   = this;
	_lazy->prev    = nullptr;
	_lazy->next    = LazyFrames::first;
	if (_lazy->next)
		_lazy->next->prev = _lazy;
	LazyFrames::first = _lazy;
	_lazy->offset.reserve(count);
	_lazy->size.reserve(count);
	for (uint32 i = 0; i < count; i++) {
		const uint8 *e      = data + head + i * entry;
		const uint32 offset = READ_LE_UINT32(e) & 0xFFFFFF;
		uint32       size   = crusader ? READ_LE_UINT32(e + 4) : READ_LE_UINT16(e + 4);
		if (offset >= total || size > total) {
			// Upstream stops here too.
			warning("shape %u: frame %u is not in the file", (unsigned)shapenum, (unsigned)i);
			break;
		}
		// Both formats' readers look up to 8 bytes further than the size.
		size = MIN(size + 8, total - offset);
		_lazy->offset.push_back(offset);
		_lazy->size.push_back(size);
	}
	_lazy->used.resize(_lazy->offset.size());
	_frames.resize(_lazy->offset.size());
	if (have == total) {
		for (uint32 i = 0; i < _frames.size(); i++)
			keepFrame(i, data + _lazy->offset[i]);
	}
	delete[] data;
}

const ShapeFrame *Shape::keepFrame(uint32 frame, const uint8 *data) const {
	RawShapeFrame raw(data, _lazy->size[frame] - (_lazy->format == &CrusaderShapeFormat ? 0 : 8), _lazy->format);
	_frames[frame]     = new ShapeFrame(&raw);
	_lazy->used[frame] = s_paint;
	s_frameBytes += frame_bytes(_frames[frame]);
	return _frames[frame];
}

const ShapeFrame *Shape::lazyFrame(uint32 frame) const {
	if (_frames[frame] != nullptr) {
		_lazy->used[frame] = s_paint;
		return _frames[frame];
	}
	uint8 *data = _lazy->archive->getRawPart(_shapeNum, _lazy->offset[frame], _lazy->size[frame]);
	if (data == nullptr) {
		warning("shape %u: could not read frame %u", (unsigned)_shapeNum, (unsigned)frame);
		return nullptr;
	}
	const ShapeFrame *read = keepFrame(frame, data);
	delete[] data;
	return read;
}

void Shape::forgetLazy() {
	if (_lazy == nullptr)
		return;
	for (uint32 i = 0; i < _frames.size(); i++) {
		if (_frames[i] != nullptr)
			s_frameBytes -= frame_bytes(_frames[i]);
	}
	(_lazy->prev ? _lazy->prev->next : LazyFrames::first) = _lazy->next;
	if (_lazy->next)
		_lazy->next->prev = _lazy->prev;
	delete _lazy;
	_lazy = nullptr;
}

// Before a paint: nobody holds a frame then.
void Shape::trimFrames() {
	s_paint++;
	if (s_frameBytes <= kFrameBudget)
		return;
	const uint32 goal = kFrameBudget / 4 * 3;
	for (uint32 age = 4096; age >= kKeepPaints && s_frameBytes > goal; age /= 2) {
		for (LazyFrames *lazy = LazyFrames::first; lazy != nullptr; lazy = lazy->next) {
			Common::Array<ShapeFrame *> &frames = lazy->shape->_frames;
			for (uint32 i = 0; i < frames.size(); i++) {
				if (frames[i] != nullptr && s_paint - lazy->used[i] > age) {
					s_frameBytes -= frame_bytes(frames[i]);
					delete frames[i];
					frames[i] = nullptr;
				}
			}
		}
	}
}
