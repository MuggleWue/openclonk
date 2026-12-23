/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */
// Choose the picture of a player from the player's own pictures and cut it out

#ifndef INC_C4StartupPortraitDlg
#define INC_C4StartupPortraitDlg

#include "gui/C4Gui.h"

#include <vector>

// A picture in memory, seen through a square frame
class C4PictureCutout
{
public:
	bool Load(const char *filename); // PNG or JPEG
	bool IsLoaded() const { return !pixels.empty(); }
	int GetWidth() const { return width; }
	int GetHeight() const { return height; }
	const std::vector<uint32_t> &GetPixels() const { return pixels; }

	// The frame in pixels of the picture. It may be larger than the picture.
	float GetFrameSize() const { return frame_size; }
	float GetFrameX() const { return center_x - frame_size / 2; }
	float GetFrameY() const { return center_y - frame_size / 2; }

	void Set(int new_width, int new_height, std::vector<uint32_t> &&new_pixels);
	void Move(float dx, float dy); // in pixels of the picture
	void Zoom(float factor);       // larger than one: the picture gets larger
	void Rotate();                 // clockwise by 90 degrees

	// What is in the frame. Outside of the picture, it is transparent.
	std::vector<uint32_t> Render(int size) const;

private:
	void ResetFrame();
	void LimitFrame();

	int width{0}, height{0};
	std::vector<uint32_t> pixels;
	float center_x{0}, center_y{0}, frame_size{1};
};

class C4StartupPortraitDlg : public C4GUI::Dialog
{
public:
	enum class Result { Unchanged, Default, Picture };

	// shown_picture: what the player has now; can_reset: whether that is a picture of their own
	C4StartupPortraitDlg(const C4Facet &shown_picture, const C4Facet &default_picture, bool can_reset);
	~C4StartupPortraitDlg() override;

	Result GetResult() const { return result; }
	const C4PictureCutout &GetCutout() const { return cutout; }

protected:
	const char *GetID() override { return "PortraitDlg"; }
	void OnIdle() override;

private:
	class Preview;

	void OnChooseBtn(C4GUI::Control *);
	void OnDefaultBtn(C4GUI::Control *);
	void OnSmallerBtn(C4GUI::Control *);
	void OnLargerBtn(C4GUI::Control *);
	void OnRotateBtn(C4GUI::Control *);
	void LoadPicture(const char *filename);
	void UpdateControls();

	C4Facet default_picture;
	bool can_reset;
	bool waiting{false};
	Result result{Result::Unchanged};
	C4PictureCutout cutout;
	Preview *preview;
	C4GUI::Button *default_button, *smaller_button, *larger_button, *rotate_button;
	C4GUI::Label *hint;
};

#endif
