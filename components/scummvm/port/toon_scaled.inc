// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Toonstruck: the pixel loop of Animation::drawFrameWithMaskAndScale(), for
// CMakeLists.txt to put before upstream's. Upstream divides twice and checks
// four borders for each pixel, and every person and animal in a scene goes
// through it. Here the source column of each pixel is in a table, made once
// for a frame, and the borders are cut off first. The pixels are the same,
// upstream's reading of a 640 pixels wide mask past its right edge included.
if (scale > 0) {
	const int left = MAX<int>(xx1, 0), right = MIN<int>(xx2, TOON_BACKBUFFER_WIDTH);
	const int top = MAX<int>(yy1, 0), bottom = MIN<int>(yy2, TOON_BACKBUFFER_HEIGHT);
	static uint16 columns[TOON_BACKBUFFER_WIDTH];
	for (int x = left; x < right; ++x)
		columns[x] = (x - xx1) * 1024 / scale;

	const byte *shadow = _shadowFlag ? _vm->getShadowLUT() : nullptr;
	for (int y = top; y < bottom; ++y) {
		const uint32 maskStart = y * destPitchMask;
		if (maskStart >= maskDataSize)
			break;
		const int end = MIN<int>(right, maskDataSize - maskStart);
		const uint8 *src = c + (int16)((y - yy1) * 1024 / scale) * w;
		const uint8 *maskRow = curRowMask + maskStart;
		uint8 *dst = curRow + y * destPitch;
		for (int x = left; x < end; ++x) {
			const uint8 cc = src[columns[x]];
			if (cc && maskRow[x] >= zz)
				dst[x] = shadow ? shadow[dst[x]] : cc;
		}
	}
	return;
}
