/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2026, The OpenClonk Team and contributors
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 *
 * "Clonk" is a registered trademark of Matthes Bender, used with permission.
 * See accompanying file "TRADEMARK" for details.
 *
 * To redistribute this file separately, substitute the full license texts
 * for the above references.
 */

/* A texture that takes the place of the window's framebuffer until the frame is shown */

#ifndef INC_C4PictureBuffer
#define INC_C4PictureBuffer

// Used where the framebuffer of the window has drawbacks:
// - iOS: copying from it for the glass effects goes through the processor. The texture
//   can be read by the graphics chip directly.
// - SailfishOS: the picture has to be turned.
// Belongs to one context, which has to be current for all functions.
class C4PictureBuffer
{
public:
	// How positions on the screen (0 to 1, from the top left; third component 1) become
	// positions in the picture
	struct Placement
	{
		float x[3]{1, 0, 0}, y[3]{0, 1, 0};
	};

	// Makes the texture the target for everything drawn to the screen
	bool Bind(int width, int height);
	// Draws the texture into the framebuffer of the window
	void Present(unsigned int window_framebuffer, int width, int height, const Placement &placement);
	void Clear();

	unsigned int GetFramebuffer() const { return framebuffer; }
	unsigned int GetTexture() const { return color; }
	int GetWidth() const { return width; }
	int GetHeight() const { return height; }

private:
	bool Create();
	bool CreateProgram();

	unsigned int framebuffer{0}, color{0}, depth{0}, program{0}, vertex_array{0};
	int uniform_x{-1}, uniform_y{-1};
	int width{0}, height{0};
	bool failed{false};
};

#endif // INC_C4PictureBuffer
