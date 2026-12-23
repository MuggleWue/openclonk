/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#include "C4Include.h"
#include "gui/C4StartupPortraitDlg.h"

#include "c4group/C4Language.h"
#include "game/C4Application.h"
#include "graphics/C4Draw.h"
#include "graphics/C4GraphicsResource.h"
#include "gui/C4FileSelDlg.h"
#include "gui/C4MouseControl.h"
#include "gui/C4StartupRail.h"
#include "platform/C4ImagePicker.h"

#include <cmath>

namespace
{
	constexpr int MaxPictureSize = 1024; // larger pictures are scaled down when they are loaded
	constexpr float MaxZoom = 8.0f;      // relative to the frame that fills with the picture
	constexpr float ZoomStep = 1.2f;

	// Average color of a square with sides of the given size around a point. Transparent outside of the picture.
	uint32_t Sample(const uint32_t *pixels, int width, int height, float center_x, float center_y, float size)
	{
		const int steps = Clamp(int(std::ceil(size)), 1, 16);
		float sum[4] = {};
		for (int step_y = 0; step_y < steps; ++step_y)
			for (int step_x = 0; step_x < steps; ++step_x)
			{
				const float x = center_x + ((step_x + 0.5f) / steps - 0.5f) * size, y = center_y + ((step_y + 0.5f) / steps - 0.5f) * size;
				if (x < 0 || y < 0 || x >= width || y >= height) continue;
				const float left = std::floor(x - 0.5f), top = std::floor(y - 0.5f);
				const float part_x = x - 0.5f - left, part_y = y - 0.5f - top;
				for (int corner = 0; corner < 4; ++corner)
				{
					const int px = Clamp(int(left) + corner % 2, 0, width - 1), py = Clamp(int(top) + corner / 2, 0, height - 1);
					const uint32_t color = pixels[size_t(py) * width + px];
					const float alpha = (corner % 2 ? part_x : 1 - part_x) * (corner / 2 ? part_y : 1 - part_y) * (color >> 24);
					sum[3] += alpha;
					for (int channel = 0; channel < 3; ++channel) sum[channel] += alpha * ((color >> (8 * channel)) & 0xff);
				}
			}
		if (sum[3] <= 0) return 0;
		uint32_t result = uint32_t(Clamp(int(std::lround(sum[3] / (steps * steps))), 0, 255)) << 24;
		for (int channel = 0; channel < 3; ++channel)
			result |= uint32_t(Clamp(int(std::lround(sum[channel] / sum[3])), 0, 255)) << (8 * channel);
		return result;
	}
}

/* C4PictureCutout */

bool C4PictureCutout::Load(const char *filename)
{
	C4DecodedImage image;
	if (!C4Surface::DecodeImageFromFile(filename, GetExtension(filename), image)) return false;
	if (image.Wdt <= 0 || image.Hgt <= 0 || !image.Pixels) return false;
	const float scale = std::max(1.0f, float(std::max(image.Wdt, image.Hgt)) / MaxPictureSize);
	const int new_width = std::max(1, int(image.Wdt / scale)), new_height = std::max(1, int(image.Hgt / scale));
	std::vector<uint32_t> new_pixels(size_t(new_width) * new_height);
	if (scale == 1.0f)
		std::copy_n(image.Pixels.get(), new_pixels.size(), new_pixels.begin());
	else
		for (int y = 0; y < new_height; ++y)
			for (int x = 0; x < new_width; ++x)
				new_pixels[size_t(y) * new_width + x] = Sample(image.Pixels.get(), image.Wdt, image.Hgt, (x + 0.5f) * scale, (y + 0.5f) * scale, scale);
	Set(new_width, new_height, std::move(new_pixels));
	return true;
}

void C4PictureCutout::Set(int new_width, int new_height, std::vector<uint32_t> &&new_pixels)
{
	width = new_width;
	height = new_height;
	pixels = std::move(new_pixels);
	ResetFrame();
}

void C4PictureCutout::ResetFrame()
{
	center_x = width / 2.0f;
	center_y = height / 2.0f;
	frame_size = float(std::min(width, height));
}

void C4PictureCutout::LimitFrame()
{
	// At most, the whole picture is in the frame.
	frame_size = Clamp(frame_size, std::max(1.0f, std::min(width, height) / MaxZoom), float(std::max(width, height)));
	// A side that is shorter than the frame is centered, a longer one fills the frame.
	const auto limit = [this](float center, int side)
	{
		return side <= frame_size ? side / 2.0f : Clamp(center, frame_size / 2, side - frame_size / 2);
	};
	center_x = limit(center_x, width);
	center_y = limit(center_y, height);
}

void C4PictureCutout::Move(float dx, float dy)
{
	center_x -= dx;
	center_y -= dy;
	LimitFrame();
}

void C4PictureCutout::Zoom(float factor)
{
	if (!(factor > 0)) return;
	frame_size /= factor;
	LimitFrame();
}

void C4PictureCutout::Rotate()
{
	std::vector<uint32_t> rotated(pixels.size());
	for (int y = 0; y < height; ++y)
		for (int x = 0; x < width; ++x)
			rotated[size_t(x) * height + (height - 1 - y)] = pixels[size_t(y) * width + x];
	pixels = std::move(rotated);
	const float old_x = center_x;
	center_x = height - center_y;
	center_y = old_x;
	std::swap(width, height);
	LimitFrame();
}

std::vector<uint32_t> C4PictureCutout::Render(int size) const
{
	std::vector<uint32_t> result(size_t(size) * size);
	const float scale = frame_size / size;
	for (int y = 0; y < size; ++y)
		for (int x = 0; x < size; ++x)
			result[size_t(y) * size + x] = Sample(pixels.data(), width, height, GetFrameX() + (x + 0.5f) * scale, GetFrameY() + (y + 0.5f) * scale, scale);
	return result;
}

/* The square with the picture */

class C4StartupPortraitDlg::Preview : public C4GUI::Control
{
public:
	Preview(const C4Rect &bounds, C4PictureCutout &cutout) : Control(bounds), cutout(cutout) {}

	void SetFixedPicture(const C4Facet &picture) { fixed_picture = picture; }
	void UpdatePicture()
	{
		surface.Clear();
		if (cutout.IsLoaded()) surface.CreateFromPixels(cutout.GetWidth(), cutout.GetHeight(), 0, cutout.GetPixels().data());
	}

	bool OnTouchZoom(float factor) override
	{
		if (!cutout.IsLoaded()) return false;
		cutout.Zoom(factor);
		return true;
	}

	void MouseInput(C4GUI::CMouse &mouse, int32_t button, int32_t x, int32_t y, uint32_t key_param) override
	{
		Control::MouseInput(mouse, button, x, y, key_param);
		if (!cutout.IsLoaded()) return;
		if (button == C4MC_Button_LeftDown && !mouse.pDragElement)
		{
			mouse.pDragElement = this;
			drag_x = x;
			drag_y = y;
		}
		else if (button == C4MC_Button_Wheel)
			cutout.Zoom(int16_t(key_param >> 16) > 0 ? ZoomStep : 1 / ZoomStep);
	}

	void DoDragging(C4GUI::CMouse &, int32_t x, int32_t y, uint32_t) override
	{
		const float scale = cutout.GetFrameSize() / rcBounds.Wdt;
		cutout.Move((x - drag_x) * scale, (y - drag_y) * scale);
		drag_x = x;
		drag_y = y;
	}

protected:
	bool IsFocusOnClick() override { return false; }
	Control *IsFocusElement() override { return nullptr; }

	void DrawElement(C4TargetFacet &cgo) override
	{
		const float x0 = float(cgo.TargetX + rcBounds.x), y0 = float(cgo.TargetY + rcBounds.y), size = float(rcBounds.Wdt);
		auto *draw = C4Application::Instance().pDraw;
		C4GUI::MenuDesign::DrawInset(cgo.Surface, x0, y0, size, size, C4GUI::MenuDesign::ButtonSecondary, C4GUI::MenuDesign::Stroke, 4.0f);
		if (!cutout.IsLoaded())
		{
			C4Facet target(cgo.Surface, int32_t(x0), int32_t(y0), rcBounds.Wdt, rcBounds.Hgt);
			fixed_picture.Draw(target);
			return;
		}
		// the part of the picture that is in the frame
		const float scale = size / cutout.GetFrameSize();
		const float left = std::max(cutout.GetFrameX(), 0.0f), top = std::max(cutout.GetFrameY(), 0.0f);
		const float right = std::min(cutout.GetFrameX() + cutout.GetFrameSize(), float(cutout.GetWidth()));
		const float bottom = std::min(cutout.GetFrameY() + cutout.GetFrameSize(), float(cutout.GetHeight()));
		draw->Blit(&surface, left, top, right - left, bottom - top, cgo.Surface,
		           x0 + (left - cutout.GetFrameX()) * scale, y0 + (top - cutout.GetFrameY()) * scale, (right - left) * scale, (bottom - top) * scale);
		// frame and thirds
		for (int i = 1; i < 3; ++i)
		{
			draw->DrawLineDw(cgo.Surface, x0 + size * i / 3, y0, x0 + size * i / 3, y0 + size, 0x50ffffff);
			draw->DrawLineDw(cgo.Surface, x0, y0 + size * i / 3, x0 + size, y0 + size * i / 3, 0x50ffffff);
		}
		draw->DrawFrameDw(cgo.Surface, int(x0), int(y0), int(x0 + size), int(y0 + size), C4GUI::MenuDesign::Accent);
	}

private:
	C4PictureCutout &cutout;
	C4Surface surface;
	C4Facet fixed_picture;
	int32_t drag_x{0}, drag_y{0};
};

/* C4StartupPortraitDlg */

namespace
{
	constexpr int32_t Margin = 12, Gap = 8, ControlsWidth = 236;

	int32_t GetPreviewSize()
	{
		return std::min<int32_t>(256, C4GUI::GetSafeRect().Hgt - C4GUI::MenuDesign::DialogTitleHeight() - 2 * Margin - 8);
	}
}

C4StartupPortraitDlg::C4StartupPortraitDlg(const C4Facet &shown_picture, const C4Facet &default_picture, bool can_reset)
	: Dialog(GetPreviewSize() + ControlsWidth + 3 * Margin, C4GUI::MenuDesign::DialogTitleHeight() + GetPreviewSize() + 2 * Margin, LoadResStr("IDS_DLG_PLAYERPICTURE"), false),
	  default_picture(default_picture), can_reset(can_reset)
{
	UpdateSize();
	const int32_t size = GetPreviewSize();
	preview = new Preview(C4Rect(Margin, Margin, size, size), cutout);
	preview->SetFixedPicture(shown_picture);
	AddElement(preview);

	typedef C4GUI::CallbackButton<C4StartupPortraitDlg, C4GUI::IconButton> PortraitButton;
	const int32_t x = 2 * Margin + size, height = C4GUI::MenuDesign::TouchTargetHeight();
	int32_t y = Margin;
	auto *choose_button = new PortraitButton(StartupSymbol::AsIcon(StartupSymbol::Picture), C4Rect(x, y, ControlsWidth, height), '\0', &C4StartupPortraitDlg::OnChooseBtn);
	choose_button->SetText(LoadResStr("IDS_BTN_CHOOSEPICTURE"));
	AddElement(choose_button);
	y += height + Gap;

	// These two rows are never shown at the same time.
	default_button = new PortraitButton(StartupSymbol::AsIcon(StartupSymbol::Players), C4Rect(x, y, ControlsWidth, height), '\0', &C4StartupPortraitDlg::OnDefaultBtn);
	default_button->SetText(LoadResStr("IDS_BTN_DEFAULTPICTURE"));
	AddElement(default_button);
	const int32_t tool_width = (ControlsWidth - 2 * Gap) / 3;
	int32_t tool_x = x;
	const auto add_tool = [&](StartupSymbol::Type symbol, const char *tip, C4GUI::DlgCallback<C4StartupPortraitDlg>::Func callback)
	{
		auto *button = new PortraitButton(StartupSymbol::AsIcon(symbol), C4Rect(tool_x, y, tool_width, height), '\0', callback);
		button->SetToolTip(LoadResStr(tip));
		AddElement(button);
		tool_x += tool_width + Gap;
		return button;
	};
	smaller_button = add_tool(StartupSymbol::Minus, "IDS_DLGTIP_PICTURESMALLER", &C4StartupPortraitDlg::OnSmallerBtn);
	larger_button = add_tool(StartupSymbol::Plus, "IDS_DLGTIP_PICTURELARGER", &C4StartupPortraitDlg::OnLargerBtn);
	rotate_button = add_tool(StartupSymbol::Rotate, "IDS_DLGTIP_PICTUREROTATE", &C4StartupPortraitDlg::OnRotateBtn);
	y += height + Gap;

	CStdFont &font = C4Application::Instance().GraphicsResource.TextFont;
	hint = new C4GUI::Label("", C4Rect(x, y, ControlsWidth, font.GetLineHeight()), ACenter, C4GUI::MenuDesign::TextSecondary, &font, false, false);
	AddElement(hint);

	y = Margin + size - 2 * height - Gap;
	AddElement(new C4GUI::OKButton(C4Rect(x, y, ControlsWidth, height)));
	AddElement(new C4GUI::CancelButton(C4Rect(x, y + height + Gap, ControlsWidth, height)));
	UpdateControls();
}

C4StartupPortraitDlg::~C4StartupPortraitDlg()
{
	if (waiting) C4ImagePicker::Cancel();
}

void C4StartupPortraitDlg::UpdateControls()
{
	const bool loaded = cutout.IsLoaded();
	default_button->SetVisibility(!loaded && can_reset);
	smaller_button->SetVisibility(loaded);
	larger_button->SetVisibility(loaded);
	rotate_button->SetVisibility(loaded);
	hint->SetText(waiting ? LoadResStr("IDS_MSG_PICTURELOADING") : loaded ? LoadResStr("IDS_MSG_MOVEPICTURE") : "");
}

void C4StartupPortraitDlg::OnChooseBtn(C4GUI::Control *)
{
	if (waiting) C4ImagePicker::Cancel();
	C4ImagePicker::Start();
	waiting = true;
	UpdateControls();
}

void C4StartupPortraitDlg::OnIdle()
{
	if (!waiting) return;
	std::string path;
	bool temporary = false;
	const C4ImagePicker::State state = C4ImagePicker::Poll(path, temporary);
	if (state == C4ImagePicker::State::Pending) return;
	waiting = false;
	UpdateControls();
	if (state == C4ImagePicker::State::Chosen)
	{
		LoadPicture(path.c_str());
		if (temporary) EraseFile(path.c_str());
	}
	else if (state == C4ImagePicker::State::Failed)
	{
		// Some desktop systems and SailfishOS have no file dialog of their own.
#ifdef OC_PLATFORM_SAILFISH
		const bool use_own_dialog = true;
#else
		const bool use_own_dialog = !C4GUI::MenuDesign::IsTouch();
#endif
		if (!use_own_dialog)
			GetScreen()->ShowErrorMessage(LoadResStr("IDS_ERR_LOADPICTURE"));
		else if (C4PortraitSelDlg::SelectPortrait(GetScreen(), &path) && !path.empty())
			LoadPicture(path.c_str());
	}
}

void C4StartupPortraitDlg::LoadPicture(const char *filename)
{
	if (!cutout.Load(filename))
	{
		GetScreen()->ShowErrorMessage(LoadResStr("IDS_ERR_LOADPICTURE"));
		return;
	}
	result = Result::Picture;
	preview->UpdatePicture();
	UpdateControls();
}

void C4StartupPortraitDlg::OnDefaultBtn(C4GUI::Control *)
{
	result = Result::Default;
	can_reset = false;
	preview->SetFixedPicture(default_picture);
	UpdateControls();
}

void C4StartupPortraitDlg::OnSmallerBtn(C4GUI::Control *)
{
	cutout.Zoom(1 / ZoomStep);
}

void C4StartupPortraitDlg::OnLargerBtn(C4GUI::Control *)
{
	cutout.Zoom(ZoomStep);
}

void C4StartupPortraitDlg::OnRotateBtn(C4GUI::Control *)
{
	cutout.Rotate();
	preview->UpdatePicture();
}
