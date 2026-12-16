// Updated By the ROX_ENGINE
// Copyright (C) 2024 Torox Project
// Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
//
// This file was modified by the Torox Project.
// 
// This file incorporates code from the nya-engine project, which is licensed under the MIT License.
// See the LICENSE-MIT file in the root directory for more information.
//
// This file is also part of the Rox-engine, which is licensed under a dual-license system:
// 1. Free Use License (for non-commercial and commercial use under specific conditions)
// 2. Commercial License (for use on proprietary platforms)
// See the LICENSE file in the root directory for the full Rox-engine license terms.

#include "RoxBitmap.h"
#include "RoxMemory/RoxAlignAlloc.h"
#include "RoxMemory/RoxTmpBuffers.h"

#include <cstring>
#include <vector>

namespace RoxRender
{
	inline uint32_t average(uint32_t a, uint32_t b) { return (((a ^ b) & 0xfefefefeU) >> 1) + (a & b); }

	inline uint32_t loadU32(const uint8_t* p)
	{
		uint32_t v;
		std::memcpy(&v, p, sizeof(v));
		return v;
	}

	inline void storeU32(uint8_t* p, uint32_t v)
	{
		std::memcpy(p, &v, sizeof(v));
	}

	void bitmap_downsample_x_rgba(const uint8_t* data, int width, int height, uint8_t* out)
	{
		for (int h = 0; h < height; ++h)
		{
			const uint8_t* hdata = data + static_cast<size_t>(h) * static_cast<size_t>(width) * 4U;
			for (int w = 0; w < width / 2; ++w, hdata += 8, out += 4)
				storeU32(out, average(loadU32(hdata), loadU32(hdata + 4)));
		}
	}

	void bitmap_downsample_x(const uint8_t* data, int width, int height, int channels, uint8_t* out)
	{
		for (int h = 0; h < height; ++h)
		{
			const uint8_t* hdata = data + (h * channels) * width;
			for (int w = 0; w < width / 2; ++w, hdata += channels * 2)
			{
				const uint8_t* wdata = hdata;
				for (int c = 0; c < channels; ++c, ++wdata)
					*out++ = (wdata[0] + wdata[channels]) / 2;
			}
		}
	}

	void bitmap_downsample_y_rgba(const uint8_t* data, int width, int height, uint8_t* out)
	{
		const size_t row_bytes = static_cast<size_t>(width) * 4U;
		for (int h = 0; h < height / 2; ++h)
		{
			const uint8_t* hdata = data + static_cast<size_t>(h) * row_bytes * 2U;
			for (int w = 0; w < width; ++w, hdata += 4, out += 4)
				storeU32(out, average(loadU32(hdata), loadU32(hdata + row_bytes)));
		}
	}

	void bitmap_downsample_y(const uint8_t* data, int width, int height, int channels, uint8_t* out)
	{
		const int stride = channels * width;
		for (int h = 0; h < height / 2; ++h)
		{
			const uint8_t* hdata = data + h * stride * 2;
			for (int w = 0; w < width; ++w, hdata += channels)
			{
				const uint8_t* wdata = hdata;
				for (int c = 0; c < channels; ++c, ++wdata)
					*out++ = (wdata[0] + wdata[stride]) / 2;
			}
		}
	}

	void bitmapDownsample2x(uint8_t* data, int width, int height, int channels)
	{
		if (!data || width <= 0 || height <= 0 || channels <= 0)
			return;

		if (channels == 4)
		{
			if (width > 1)
			{
				bitmap_downsample_x_rgba(data, width, height, data);
				width /= 2;
			}
			if (height > 1)
				bitmap_downsample_y_rgba(data, width, height, data);
		}
		else
		{
			if (width > 1)
			{
				bitmap_downsample_x(data, width, height, channels, data);
				width /= 2;
			}
			if (height > 1)
				bitmap_downsample_y(data, width, height, channels, data);
		}
	}

	void bitmapDownsample2x(const uint8_t* data, int width, int height, int channels, uint8_t* out)
	{
		if (!data || !out || width <= 0 || height <= 0 || channels <= 0)
			return;

		if (width <= 1)
		{
			if (height > 1)
				bitmap_downsample_y(data, width, height, channels, out);
			return;
		}

		if (height <= 1)
		{
			if (width > 1)
				bitmap_downsample_x(data, width, height, channels, out);
			return;
		}

		if (channels == 4)
		{
			const size_t row_bytes = static_cast<size_t>(width) * 4U;
			for (int h = 0; h < height / 2; ++h)
			{
				const uint8_t* hdata = data + static_cast<size_t>(h) * 2U * row_bytes;
				for (int w = 0; w < width / 2; ++w, hdata += 8, out += 4)
				{
					const uint32_t top = average(loadU32(hdata), loadU32(hdata + 4));
					const uint32_t bot = average(loadU32(hdata + row_bytes), loadU32(hdata + row_bytes + 4));
					storeU32(out, average(top, bot));
				}
			}
			return;
		}

		for (int h = 0; h < height / 2; ++h)
		{
			const uint8_t* hdata = data + (h * channels * 2) * width;
			for (int w = 0; w < width / 2; ++w, hdata += channels * 2)
			{
				const uint8_t* wdata = hdata;
				for (int c = 0; c < channels; ++c, ++wdata)
				{
					*out++ = (wdata[0] +
						wdata[channels] +
						wdata[channels * width] +
						wdata[channels * width + channels]) / 4;
				}
			}
		}
	}

	//================ Flip =================
	inline void swap(uint8_t* a, uint8_t* b, int channels)
	{
		uint8_t tmp;
		for (int i = 0; i < channels; ++i)
			tmp = a[i], a[i] = b[i], b[i] = tmp;
	}

	void bitmapFlipVertical(uint8_t* data, int width, int height, int channels)
	{
		const int line_size = width * channels;
		const int half = line_size * (height / 2);
		const int top = line_size * (height - 1);
		std::vector<uint8_t> line_data(line_size);
		uint8_t *line = &line_data[0], *from = data, *to = data + top;

		for (int offset = 0; offset < half; offset += line_size)
		{
			uint8_t *f = from + offset, *t = to - offset;
			memcpy(line, f, line_size);
			memcpy(f, t, line_size);
			memcpy(t, line, line_size);
		}
	}

	void bitmapFlipVertical(const uint8_t* data, int width, int height, int channels, uint8_t* out)
	{
		const int line_size = width * channels;
		out += line_size * (height - 1);
		for (int y = 0; y < height; ++y, data += line_size, out -= line_size)
			memcpy(out, data, line_size);
	}

	void bitmapFlipHorisontal(uint8_t* data, int width, int height, int channels)
	{
		const int line_size = width * channels;
		const int size = width * height * channels;
		const int half = line_size / 2;

		for (int offset = 0; offset < size; offset += line_size)
		{
			uint8_t* ha = data + offset;
			uint8_t* hb = ha + line_size - channels;

			for (int w = 0; w < half; w += channels)
				swap(ha + w, hb - w, channels);
		}
	}

	void bitmapFlipHorisontal(const uint8_t* data, int width, int height, int channels, uint8_t* out)
	{
		const int line_size = width * channels;
		out += (width - 1) * channels;
		for (int y = 0; y < height; ++y, data += line_size, out += line_size)
		{
			for (int w = 0; w < line_size; w += channels)
				memcpy(out - w, data + w, channels);
		}
	}

	//================ Rotate =================
	void bitmapRotate_90_left(uint8_t* data, int width, int height, int channels)
	{
		if (width != height)
		{
			RoxMemory::RoxTmpBufferScoped buf(width * height * channels);
			bitmapRotate_90_left(data, width, height, channels, (uint8_t*)buf.getData());
			buf.copyTo(data, buf.getSize());
			return;
		}

		for (int y = 0; y < width; ++y)
		{
			for (int x = y + 1; x < width; ++x)
				swap(data + (y * width + x) * channels, data + (x * width + y) * channels, channels);
		}

		bitmapFlipHorisontal(data, width, height, channels);
	}

	void bitmapRotate_90_left(const uint8_t* data, int width, int height, int channels, uint8_t* out)
	{
		for (int x = 0; x < height; ++x)
		{
			for (int y = 0; y < width; ++y, data += channels)
				memcpy(out + (y * height + height - x - 1) * channels, data, channels);
		}
	}

	void bitmapRotate_90_right(uint8_t* data, int width, int height, int channels)
	{
		if (width != height)
		{
			RoxMemory::RoxTmpBufferScoped buf(width * height * channels);
			bitmapRotate_90_right(data, width, height, channels, (uint8_t*)buf.getData());
			buf.copyTo(data, buf.getSize());
			return;
		}

		for (int y = 0; y < width; ++y)
		{
			for (int x = y + 1; x < width; ++x)
				swap(data + (y * width + x) * channels, data + (x * width + y) * channels, channels);
		}

		bitmapFlipVertical(data, width, height, channels);
	}

	void bitmapRotate_90_right(const uint8_t* data, int width, int height, int channels, uint8_t* out)
	{
		for (int x = 0; x < height; ++x)
		{
			for (int y = 0; y < width; ++y, data += channels)
				memcpy(out + ((width - y - 1) * height + x) * channels, data, channels);
		}
	}

	void bitmapRotate_180(uint8_t* data, int width, int height, int channels)
	{
		const int line_size = width * channels;
		const int size = width * height * channels;
		const int top = line_size * (height - 1);
		const int half = line_size / 2;

		for (int offset = 0; offset < size; offset += line_size)
		{
			uint8_t* ha = data + top - offset;
			uint8_t* hb = data + offset + line_size - channels;

			for (int w = 0; w < half; w += channels)
				swap(ha + w, hb - w, channels);
		}

		if ((width % 2) == 1)
		{
			for (int y = 0; y < height / 2; ++y)
				swap(data + (width * y + width / 2) * channels,
				     data + (width * (height - y - 1) + width / 2) * channels, channels);
		}
	}

	void bitmapRotate_180(const uint8_t* data, int width, int height, int channels, uint8_t* out)
	{
		out += (height - 1) * width * channels + (width - 1) * channels;
		for (int i = 0; i < width * height; ++i, out -= channels, data += channels)
			memcpy(out, data, channels);
	}

	//================================================
	void bitmapCrop(uint8_t* data, int width, int height, int x, int y, int crop_width, int crop_height, int channels)
	{
		bitmapCrop(data, width, height, x, y, crop_width, crop_height, channels, data);
	}

	void bitmapCrop(const uint8_t* data, int width, int height, int x, int y, int crop_width, int crop_height,
	                int channels, uint8_t* out)
	{
		if (x < 0)
			x = 0;
		if (y < 0)
			y = 0;
		if (x + crop_width > width)
			crop_width = width - x;
		if (y + crop_height > height)
			crop_height = height - y;
		if (crop_width <= 0 || crop_height <= 0)
			return;

		data += (width * y + x) * channels;
		const int line_size = width * channels;
		const int crop_line_size = crop_width * channels;
		for (int i = 0; i < crop_height; ++i, out += crop_line_size, data += line_size)
			memmove(out, data, crop_line_size);
	}

	//================ Resize =================
	void bitmapResize(const uint8_t* data, int width, int height, int new_width, int new_height, int channels,
	                  uint8_t* out)
	{
		if (!data || !out || width <= 0 || height <= 0 || new_width <= 0 || new_height <= 0 || channels <= 0)
			return;

		const size_t stride = static_cast<size_t>(width) * static_cast<size_t>(channels);
		const uint64_t x_ratio = (static_cast<uint64_t>(width - 1) << 16) / static_cast<uint64_t>(new_width);
		const uint64_t y_ratio = (static_cast<uint64_t>(height - 1) << 16) / static_cast<uint64_t>(new_height);
		const uint64_t max_x = static_cast<uint64_t>(width - 1);
		const uint64_t max_y = static_cast<uint64_t>(height - 1);
		uint64_t y = 0;
		for (int i = 0; i < new_height; ++i)
		{
			const uint64_t yr = y >> 16;
			const uint64_t dy = y - (yr << 16);
			const uint64_t dy2 = (1ULL << 16) - dy;
			const size_t y0 = static_cast<size_t>(yr < max_y ? yr : max_y);
			const size_t y1 = (y0 + 1U < static_cast<size_t>(height)) ? (y0 + 1U) : y0;
			const uint8_t* row0 = data + y0 * stride;
			const uint8_t* row1 = data + y1 * stride;
			uint64_t x = 0;
			for (int j = 0; j < new_width; ++j)
			{
				const uint64_t xr = x >> 16;
				const uint64_t dx = x - (xr << 16);
				const uint64_t dx2 = (1ULL << 16) - dx;
				const size_t x0 = static_cast<size_t>(xr < max_x ? xr : max_x);
				const size_t x1 = (x0 + 1U < static_cast<size_t>(width)) ? (x0 + 1U) : x0;
				const uint8_t* p00 = row0 + x0 * static_cast<size_t>(channels);
				const uint8_t* p10 = row0 + x1 * static_cast<size_t>(channels);
				const uint8_t* p01 = row1 + x0 * static_cast<size_t>(channels);
				const uint8_t* p11 = row1 + x1 * static_cast<size_t>(channels);
				for (int k = 0; k < channels; ++k)
				{
					const uint64_t val =
						static_cast<uint64_t>(p00[k]) * dx2 * dy2 +
						static_cast<uint64_t>(p10[k]) * dx * dy2 +
						static_cast<uint64_t>(p01[k]) * dy * dx2 +
						static_cast<uint64_t>(p11[k]) * dx * dy;
					*out++ = static_cast<uint8_t>(val >> 32);
				}
				x += x_ratio;
			}
			y += y_ratio;
		}
	}

	//================ RGB to BGR =================
	void bitmapRgbToBgr(uint8_t* data, int width, int height, int channels)
	{
		if (!data || width <= 0 || height <= 0 || channels < 3)
			return;

		const size_t count = static_cast<size_t>(width) * static_cast<size_t>(height);
		for (size_t i = 0; i < count; ++i, data += channels)
		{
			const uint8_t tmp = data[0];
			data[0] = data[2];
			data[2] = tmp;
		}
	}

	void bitmapRgbToBgr(const uint8_t* data, int width, int height, int channels, uint8_t* out)
	{
		if (!data || !out || width <= 0 || height <= 0 || channels <= 0)
			return;

		const size_t count = static_cast<size_t>(width) * static_cast<size_t>(height);
		if (channels == 3)
		{
			for (size_t i = 0; i < count; ++i, data += 3, out += 3)
				out[0] = data[2], out[1] = data[1], out[2] = data[0];
		}
		else if (channels == 4)
		{
			for (size_t i = 0; i < count; ++i, data += 4, out += 4)
			{
				out[0] = data[2];
				out[1] = data[1];
				out[2] = data[0];
				out[3] = data[3];
			}
		}
		else
			memcpy(out, data, count * static_cast<size_t>(channels));
	}

	//================ RGBA to RGB =================
	void bitmapRgbaToRgb(uint8_t* data, int width, int height)
	{
		bitmapRgbaToRgb(data, width, height, data);
	}

	void bitmapRgbaToRgb(const uint8_t* data, int width, int height, uint8_t* out)
	{
		for (const uint8_t* to = data + width * height * 4; data < to; data += 4, out += 3)
		{
			out[0] = data[0];
			out[1] = data[1];
			out[2] = data[2];
		}
	}

	void bitmapRgraToRgb(uint8_t* data, int width, int height)
	{
		const uint8_t* to = data + width * height * 4;
		uint8_t* out = data;

		for (int i = 0; i < 2 && data < to; ++i, data += 4, out += 3)
		{
			const uint8_t r = data[0];
			out[0] = data[2];
			out[1] = data[1];
			out[2] = r;
		}

		for (; data < to; data += 4, out += 3)
		{
			out[0] = data[2];
			out[1] = data[1];
			out[2] = data[0];
		}
	}

	void bitmapRgraToRgb(const uint8_t* data, int width, int height, uint8_t* out)
	{
		for (const uint8_t* to = data + width * height * 4; data < to; data += 4, out += 3)
		{
			out[0] = data[2];
			out[1] = data[1];
			out[2] = data[0];
		}
	}

	//================ RGB to RGBA =================
	void bitmapRgbToRgba(const uint8_t* data, int width, int height, uint8_t alpha, uint8_t* out)
	{
		data += width * height * 3;
		out += width * height * 4;
		for (int i = 0; i < width * height; ++i)
		{
			out -= 4, data -= 3;
			out[0] = data[0];
			out[1] = data[1];
			out[2] = data[2];
			out[3] = alpha;
		}
	}

	void bitmapRgbToBgra(const uint8_t* data, int width, int height, uint8_t alpha, uint8_t* out)
	{
		data += width * height * 3;
		out += width * height * 4;
		for (int i = 0; i < width * height; ++i)
		{
			out -= 4, data -= 3;
			out[0] = data[2];
			out[1] = data[1];
			out[2] = data[0];
			out[3] = alpha;
		}
	}

	//================ RGB to BGRA =================
	void bitmapArgbToRgba(uint8_t* data, int width, int height)
	{
		bitmapArgbToRgba(data, width, height, data);
	}

	void bitmapArgbToRgba(const uint8_t* data, int width, int height, uint8_t* out)
	{
		if (!data || !out || width <= 0 || height <= 0)
			return;

		const size_t count = static_cast<size_t>(width) * static_cast<size_t>(height);
		for (size_t i = 0; i < count; ++i, data += 4, out += 4)
		{
			const uint32_t c = loadU32(data);
			storeU32(out, (c << 24) | (c >> 8));
		}
	}

	void bitmapArgbToBgra(uint8_t* data, int width, int height)
	{
		bitmapArgbToBgra(data, width, height, data);
	}

	void bitmapArgbToBgra(const uint8_t* data, int width, int height, uint8_t* out)
	{
		if (!data || !out || width <= 0 || height <= 0)
			return;

		const size_t count = static_cast<size_t>(width) * static_cast<size_t>(height);
		for (size_t i = 0; i < count; ++i, data += 4, out += 4)
		{
			const uint32_t c = loadU32(data);
			storeU32(out, (c << 24) | ((c << 8) & 0x00FF0000U) | ((c >> 8) & 0x0000FF00U) | (c >> 24));
		}
	}

	//================ RGB to YUV420 =================
	inline void colorToYuv420(const uint8_t* data[3], int width, int height, int channels, uint8_t* out)
	{
		if (!data || !data[0] || !data[1] || !data[2] || !out || width <= 0 || height <= 0 || channels <= 0)
			return;

		const size_t w = static_cast<size_t>(width);
		const size_t h = static_cast<size_t>(height);
		const size_t image_size = w * h;
		const size_t half_width = w / 2U;
		const size_t half_height = h / 2U;
		const size_t uv_size = half_width * half_height;

		uint8_t* dst_y = out;
		uint8_t* dst_u = dst_y + image_size;
		uint8_t* dst_v = dst_u + uv_size;
		const size_t total_bytes = image_size * static_cast<size_t>(channels);

		for (size_t i = 0; i < total_bytes; i += static_cast<size_t>(channels))
			*dst_y++ = static_cast<uint8_t>(((66 * data[0][i] + 129 * data[1][i] + 25 * data[2][i]) >> 8) + 16);

		const size_t stride = w * static_cast<size_t>(channels);
		const size_t channels2 = static_cast<size_t>(channels) * 2U;
		for (size_t y = 0; y < half_height; ++y)
		{
			size_t i = (y * 2U) * stride;
			for (size_t x = 0; x < half_width; ++x, i += channels2)
			{
				*dst_u++ = static_cast<uint8_t>(((-38 * data[0][i] - 74 * data[1][i] + 112 * data[2][i]) >> 8) + 128);
				*dst_v++ = static_cast<uint8_t>(((112 * data[0][i] - 94 * data[1][i] - 18 * data[2][i]) >> 8) + 128);
			}
		}
	}

	void bitmapRgbToYuv420(const uint8_t* data, int width, int height, int channels, uint8_t* out)
	{
		if (!data || !out || width <= 0 || height <= 0 || (channels != 1 && channels < 3))
			return;

		const uint8_t* rgb[3];
		if (channels == 1)
			rgb[0] = rgb[1] = rgb[2] = data;
		else
		{
			rgb[0] = data;
			rgb[1] = data + 1;
			rgb[2] = data + 2;
		}
		colorToYuv420(rgb, width, height, channels, out);
	}

	void bitmapBgrToYuv420(const uint8_t* data, int width, int height, int channels, uint8_t* out)
	{
		if (!data || !out || width <= 0 || height <= 0 || (channels != 1 && channels < 3))
			return;

		const uint8_t* bgr[3];
		if (channels == 1)
			bgr[0] = bgr[1] = bgr[2] = data;
		else
		{
			bgr[0] = data + 2;
			bgr[1] = data + 1;
			bgr[2] = data;
		}
		colorToYuv420(bgr, width, height, channels, out);
	}

	inline uint8_t clamp(int c) { return c < 0 ? 0 : (c > 255 ? 255 : c); }

	void bitmapYuv420ToRgb(const uint8_t* data, int width, int height, uint8_t* out)
	{
		if (!data || !out || width <= 0 || height <= 0)
			return;

		const size_t image_size = static_cast<size_t>(width) * static_cast<size_t>(height);
		const int half_width = width / 2;
		const int half_height = height / 2;
		const size_t uv_size = static_cast<size_t>(half_width) * static_cast<size_t>(half_height);
		const uint8_t* udata = data + image_size;
		const uint8_t* vdata = udata + uv_size;

		for (int y = 0; y < height; ++y)
		{
			const int cy = (half_height > 0) ? ((y / 2 < half_height) ? (y / 2) : (half_height - 1)) : 0;
			const size_t hidx = static_cast<size_t>(cy) * static_cast<size_t>(half_width);
			for (int x = 0; x < width; ++x)
			{
				const int y0 = (int)*data++;
				int u0 = 0;
				int v0 = 0;
				if (half_width > 0 && half_height > 0)
				{
					const int cx = (x / 2 < half_width) ? (x / 2) : (half_width - 1);
					const size_t idx = hidx + static_cast<size_t>(cx);
					u0 = (int)udata[idx] - 128;
					v0 = (int)vdata[idx] - 128;
				}

				const int y1 = 1192 * (y0 > 16 ? y0 - 16 : 0);
				const int u1 = 400 * u0, u2 = 2066 * u0;
				const int v1 = 1634 * v0, v2 = 832 * v0;

				*out++ = clamp((y1 + v1) >> 10);
				*out++ = clamp((y1 - v2 - u1) >> 10);
				*out++ = clamp((y1 + u2) >> 10);
			}
		}
	}

	//================ RGBA to RGB =================
	bool bitmapIsFullAlpha(const uint8_t* data, int width, int height)
	{
		data += 3;
		const uint8_t* to = data + width * height * 4;
		while (data < to)
		{
			if (*data != 0xff)
				return false;
			data += 4;
		}
		return true;
	}

}
