/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2001-2009, RedWolf Design GmbH, http://www.clonk.de/
 * Copyright (c) 2009-2016, The OpenClonk Team and contributors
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
// generic user interface
// that which can be pressed

#include "C4Include.h"
#include "game/C4Application.h"
#include "config/C4Config.h"
#include "gui/C4Gui.h"

#include "graphics/C4Draw.h"
#include "graphics/C4GraphicsResource.h"
#include "gui/C4MouseControl.h"
#include "gui/C4StartupRail.h"

namespace C4GUI
{


// --------------------------------------------------
// Button

	Button::Button(const char *szBtnText, const C4Rect &rtBounds)
			: Control(rtBounds), pCustomGfx(nullptr), pCustomGfxDown(nullptr), fDown(false), fMouseOver(false), fEnabled(true),
			  dwCustomFontClr(0), pCustomFont(nullptr)
	{
		// key callbacks
		C4CustomKey::CodeList keys;
		keys.emplace_back(K_SPACE);
		keys.emplace_back(K_RETURN);
		if (C4Config::Active().Controls.GamepadGuiControl)
			ControllerKeys::Ok(keys);
		pKeyButton = std::make_unique<C4KeyBinding>(keys, "GUIButtonPress", KEYSCOPE_Gui,
		                              new ControlKeyCB<Button>(*this, &Button::KeyButtonDown, &Button::KeyButtonUp), C4CustomKey::PRIO_Ctrl);
		sText = "";
		// set new button text
		SetText(szBtnText);
	}

	void Button::SetText(const char *szToText)
	{
		// set new button text
		if (szToText)
		{
			sText = szToText;
			// expand hotkey markup
			ExpandHotkeyMarkup(sText, cHotkey);
		}
		else
		{
			sText="";
			cHotkey=0;
		}
	}

	bool Button::OnHotkey(uint32_t cHotkey)
	{
		// if hotkey matches, press the button
		if (this->cHotkey == cHotkey && fEnabled)
		{
			OnPress();
			return true;
		}
		else return false;
	}

	void Button::DrawElement(C4TargetFacet &cgo)
	{
		const bool fModern = MenuDesign::IsEnabled(this);
		const bool fHighlight = fEnabled && (HasDrawFocus() || (fMouseOver && IsInActiveDlg(false)));
		// draw base
		if (fModern && !fDown && pParent && pParent == GetDlg() && GetDlg()->IsFullscreenDialog())
			// right on the picture: a piece of glass of its own
			MenuDesign::DrawGlass(cgo.Surface, cgo.TargetX + rcBounds.x, cgo.TargetY + rcBounds.y, rcBounds.Wdt, rcBounds.Hgt,
			                      MenuDesign::Panel, fHighlight ? MenuDesign::Accent : MenuDesign::Stroke, std::min(16.0f, rcBounds.Hgt / 3.0f));
		else if (fModern)
			MenuDesign::DrawPanel(cgo.Surface, cgo.TargetX + rcBounds.x, cgo.TargetY + rcBounds.y, rcBounds.Wdt, rcBounds.Hgt,
			                      fDown ? MenuDesign::Selection : fEnabled ? MenuDesign::Button : MenuDesign::ButtonSecondary, fHighlight ? MenuDesign::Accent : MenuDesign::Stroke,
			                      std::min(12.0f, rcBounds.Hgt / 3.0f));
		else if (fDown)
			// pressed
			DrawBar(cgo, pCustomGfxDown ? *pCustomGfxDown : C4Application::Instance().GraphicsResource.barButtonD);
		else
			// released
			DrawBar(cgo, pCustomGfx ? *pCustomGfx : C4Application::Instance().GraphicsResource.barButton);
		// get text pos
		int32_t x0 = cgo.TargetX + rcBounds.x, y0 = cgo.TargetY + rcBounds.y, x1 = cgo.TargetX + rcBounds.x + rcBounds.Wdt - 1, y1 = cgo.TargetY + rcBounds.y + rcBounds.Hgt - 1;
		int32_t iTxtOff = fDown ? 1 : 0;
		// draw selection highlight
		if (!fModern && fEnabled) if (HasDrawFocus() || (fMouseOver && IsInActiveDlg(false)))
			{
				C4Application::Instance().pDraw->SetBlitMode(C4GFXBLIT_ADDITIVE);
				C4Application::Instance().GraphicsResource.fctButtonHighlight.DrawX(cgo.Surface, x0+5, y0+3, rcBounds.Wdt-10, rcBounds.Hgt-6);
				C4Application::Instance().pDraw->ResetBlitMode();
			}
		// draw text
		int32_t iTextHgt = rcBounds.Hgt-2;
		CStdFont &rUseFont = pLabelFont ? *pLabelFont : fModern ? C4Application::Instance().GraphicsResource.TextFont :
		  (C4Application::Instance().GraphicsResource.TitleFont.GetFontHeight() > iTextHgt ?
		   (C4Application::Instance().GraphicsResource.CaptionFont.GetFontHeight() > iTextHgt ?
		    C4Application::Instance().GraphicsResource.TextFont :
		    C4Application::Instance().GraphicsResource.CaptionFont) :
				   C4Application::Instance().GraphicsResource.TitleFont);
		// long texts shrink a bit rather than touch the rim
		float text_zoom = 1.0f;
		if (fModern)
		{
			const int32_t text_wdt = rUseFont.GetTextWidth(sText.c_str(), true), room = rcBounds.Wdt - 16;
			if (text_wdt > room && room > 0) text_zoom = std::max(0.7f, float(room) / text_wdt);
		}
		iTextHgt = int32_t(rUseFont.GetFontHeight() * text_zoom);
		C4Application::Instance().pDraw->TextOut(sText.c_str(), rUseFont, text_zoom, cgo.Surface, (x0+x1)/2 + iTxtOff, (y0+y1-iTextHgt)/2 + iTxtOff, fModern ? (fEnabled ? MenuDesign::TextPrimary : 0x80b8c4d4) : fEnabled ? C4GUI_ButtonFontClr : C4GUI_InactCaptionFontClr, ACenter, true);
	}

	bool Button::KeyButtonDown()
{
		// not on disabled
		if (!fEnabled) return false;
		// space downs button
		SetDown();
		return true;
	}

	bool Button::KeyButtonUp()
	{
		// space press activates button
		if (!fDown) return false;
		SetUp(true);
		if (fEnabled) OnPress();
		return true;
	}

	void Button::MouseInput(CMouse &rMouse, int32_t iButton, int32_t iX, int32_t iY, uint32_t dwKeyParam)
	{
		// inherited
		Control::MouseInput(rMouse, iButton, iX, iY, dwKeyParam);
		// process left down and up
		if (fEnabled) switch (iButton)
			{
			case C4MC_Button_LeftDown:

				// mark button as being down
				SetDown();
				// remember drag target
				// no dragging movement will be done w/o drag component assigned
				// but it should be remembered if the user leaves the button with the mouse down
				// and then re-enters w/o having released the button
				if (!rMouse.pDragElement) rMouse.pDragElement = this;
				break;

			case C4MC_Button_LeftUp:
				// only if button was down... (might have dragged here)
				if (fDown)
				{
					// it's now up :)
					SetUp(true);
					// process event
					OnPress();
				}
				break;
			};
	}

	void Button::MouseEnter(CMouse &rMouse)
	{
		Control::MouseEnter(rMouse);
		// remember mouse state for button highlight
		fMouseOver = true;
		// mouse re-enters with left button down?
		if (rMouse.pDragElement == this) if (fEnabled) SetDown();
	}

	void Button::MouseLeave(CMouse &rMouse)
	{
		Control::MouseLeave(rMouse);
		// mouse left
		fMouseOver = false;
		// reset down-state if mouse leves with button down
		if (rMouse.pDragElement == this) if (fEnabled) SetUp(false);
	}

	void Button::OnPress()
	{
		// nothing in base
	}

	void Button::SetDown()
	{
		// already down?
		if (fDown) return;
		// play sound
		GUISound("UI::Tick");
		// set down
		fDown = true;
	}

	void Button::SetUp(bool fPress)
	{
		// already up?
		if (!fDown) return;
		// play sound
		GUISound(fPress ? "UI::Click" : "UI::Tick");
		// set up
		fDown = false;
	}


// --------------------------------------------------------
// IconButton

	void IconButton::DrawElement(C4TargetFacet &cgo)
	{
		// get drawing bounds
		int32_t x0 = cgo.TargetX + rcBounds.x, y0 = cgo.TargetY + rcBounds.y;
		const bool fModern = MenuDesign::IsEnabled(this);
		const bool fHighlighted = fEnabled && (fHighlight || HasDrawFocus() || (fMouseOver && IsInActiveDlg(false)));
		if (fModern && iIcon == Ico_Close)
		{
			// a round button with a cross
			MenuDesign::DrawInset(cgo.Surface, x0, y0, rcBounds.Wdt, rcBounds.Hgt, fDown ? MenuDesign::Selection : MenuDesign::Button,
			                      fHighlighted ? MenuDesign::Accent : MenuDesign::Stroke, rcBounds.Hgt / 2.0f);
			DrawFormCross(cgo.Surface, x0, y0, rcBounds.Hgt, MenuDesign::TextPrimary);
			return;
		}
		const bool fSymbol = fModern && StartupSymbol::HasSymbol(iIcon);
		if (fModern)
			MenuDesign::DrawPanel(cgo.Surface, x0, y0, rcBounds.Wdt, rcBounds.Hgt,
			                      fDown || fHighlight || StartupSymbol::IsSwitchedOn(iIcon) ? MenuDesign::Selection : MenuDesign::ButtonSecondary,
			                      fHighlighted ? MenuDesign::Accent : MenuDesign::Stroke, std::min(12.0f, rcBounds.Hgt / 3.0f));
		// draw selection highlight
		if (!fModern && fEnabled) if (fHighlight || HasDrawFocus() || (fMouseOver && IsInActiveDlg(false)))
			{
				C4Application::Instance().pDraw->SetBlitMode(C4GFXBLIT_ADDITIVE);
				C4Application::Instance().GraphicsResource.fctButtonHighlightRound.DrawX(cgo.Surface, x0, y0, rcBounds.Wdt, rcBounds.Hgt);
				C4Application::Instance().pDraw->ResetBlitMode();
			}
		// draw the icon
		if (fHasClr && fctIcon.Surface) fctIcon.Surface->SetClr(dwClr);
		if (fModern && !fSymbol && !fctIcon.Surface)
		{
			// caption only
			CStdFont &font = pCustomFont ? *pCustomFont : C4Application::Instance().GraphicsResource.TextFont;
			const int32_t text_wdt = std::max(1, font.GetTextWidth(sText.c_str(), true));
			const float zoom = std::clamp(float(rcBounds.Wdt - 10) / text_wdt, 0.65f, 1.0f);
			C4Application::Instance().pDraw->TextOut(sText.c_str(), font, zoom, cgo.Surface, x0 + rcBounds.Wdt / 2, y0 + (rcBounds.Hgt - font.GetFontHeight() * zoom) / 2,
			                                         fEnabled ? MenuDesign::TextPrimary : MenuDesign::TextSecondary, ACenter, true);
			return;
		}
		if (fModern && rcBounds.Wdt >= 2 * rcBounds.Hgt)
		{
			// wide button: icon and caption side by side
			const int32_t icon_hgt = fSymbol ? rcBounds.Hgt * 11 / 20 : rcBounds.Hgt - 8;
			const int32_t icon_size = fSymbol ? icon_hgt : fctIcon.Wdt > fctIcon.Hgt && fctIcon.Hgt ? std::min<int32_t>(icon_hgt * fctIcon.Wdt / fctIcon.Hgt, rcBounds.Wdt / 2) : icon_hgt;
			CStdFont &font = pCustomFont ? *pCustomFont : C4Application::Instance().GraphicsResource.TextFont;
			const int32_t text_wdt = sText.empty() ? 0 : font.GetTextWidth(sText.c_str(), true), room = rcBounds.Wdt - icon_size - 18;
			const float zoom = text_wdt > room ? std::max(0.65f, float(room) / text_wdt) : 1.0f;
			const float shown_wdt = text_wdt ? text_wdt * zoom + 6 : 0;
			const float x = x0 + (rcBounds.Wdt - icon_size - shown_wdt) / 2;
			if (fSymbol)
				StartupSymbol::DrawIcon(cgo.Surface, iIcon, x, y0 + (rcBounds.Hgt - icon_hgt) / 2.0f, icon_size, fEnabled);
			else
				fctIcon.DrawX(cgo.Surface, x, y0 + 4, icon_size, icon_hgt);
			if (text_wdt)
				C4Application::Instance().pDraw->TextOut(sText.c_str(), font, zoom, cgo.Surface, x + icon_size + 6, y0 + (rcBounds.Hgt - font.GetFontHeight() * zoom) / 2,
				                                         fEnabled ? MenuDesign::TextPrimary : MenuDesign::TextSecondary, ALeft, true);
			return;
		}
		if (fSymbol)
		{
			const float size = std::min(rcBounds.Wdt, rcBounds.Hgt) * 0.5f;
			StartupSymbol::DrawIcon(cgo.Surface, iIcon, x0 + (rcBounds.Wdt - size) / 2, y0 + (rcBounds.Hgt - size) / 2, size, fEnabled);
		}
		else
			fctIcon.DrawX(cgo.Surface, x0, y0, rcBounds.Wdt, rcBounds.Hgt);
		// "button" down?
		if (!fModern && fEnabled) if (fDown || fHighlight)
			{
				C4Application::Instance().pDraw->SetBlitMode(C4GFXBLIT_ADDITIVE);
				C4Application::Instance().GraphicsResource.fctButtonHighlightRound.DrawX(cgo.Surface, x0, y0, rcBounds.Wdt, rcBounds.Hgt);
				C4Application::Instance().pDraw->ResetBlitMode();
			}
		// some icon buttons have captions. draw caption below button
		if (!sText.empty())
		{
			CStdFont &rUseFont = pCustomFont ? *pCustomFont : C4Application::Instance().GraphicsResource.TextFont;
			C4Application::Instance().pDraw->TextOut(sText.c_str(), rUseFont, 1.0f, cgo.Surface, x0+rcBounds.Wdt/2, y0+rcBounds.Hgt, MenuDesign::TextColor(pCustomFont ? dwCustomFontClr : C4GUI_CaptionFontClr, this), ACenter);
		}
	}

	IconButton::IconButton(Icons eUseIcon, const C4Rect &rtBounds, char caHotkey, const char *tooltip_text)
			: Button("", rtBounds), dwClr(0u), fHasClr(false), fHighlight(false)
	{
		// ctor
		cHotkey = caHotkey;
		SetIcon(eUseIcon);
		// set tooltip and expand hotkey
		if (tooltip_text)
		{
			std::string tooltip_text_buf(tooltip_text);
			if (!cHotkey) ExpandHotkeyMarkup(tooltip_text_buf, cHotkey, true);
			SetToolTip(tooltip_text_buf.c_str(), true);

		}
	}

	void IconButton::SetIcon(Icons eUseIcon)
	{
		iIcon = eUseIcon;
		if (eUseIcon>=0) fctIcon = Icon::GetIconFacet(eUseIcon); else fctIcon.Surface=nullptr;
	}



// --------------------------------------------------------
// ArrowButton

	ArrowButton::ArrowButton(ArrowFct eDir, const C4Rect &rtBounds, char cHotkey)
			: Button("", rtBounds), eDir(eDir)
	{
		// ctor
		this->cHotkey = cHotkey;
	}

	void ArrowButton::DrawElement(C4TargetFacet &cgo)
	{
		// get drawing bounds
		int32_t x0 = cgo.TargetX + rcBounds.x, y0 = cgo.TargetY + rcBounds.y;
		const bool fModern = MenuDesign::IsEnabled(this);
		const bool fHighlighted = fEnabled && (HasDrawFocus() || (fMouseOver && IsInActiveDlg(false)));
		if (fModern)
		{
			MenuDesign::DrawInset(cgo.Surface, x0, y0, rcBounds.Wdt, rcBounds.Hgt, fDown ? MenuDesign::Selection : MenuDesign::ButtonSecondary,
			                      fHighlighted ? MenuDesign::Accent : MenuDesign::Stroke, std::min(12.0f, rcBounds.Hgt / 3.0f));
			// a chevron that points in the direction
			const float size = std::min(rcBounds.Wdt, rcBounds.Hgt) * 0.18f, thickness = std::max(1.5f, size * 0.3f);
			const float cx = x0 + rcBounds.Wdt / 2.0f, cy = y0 + rcBounds.Hgt / 2.0f;
			const uint32_t clr = fEnabled ? MenuDesign::TextPrimary : MenuDesign::TextSecondary;
			const auto stroke = [&](float along, float across, float along2, float across2)
			{
				const float dir = eDir == Left ? -1.0f : 1.0f;
				if (eDir == Down)
					DrawFormStroke(cgo.Surface, cx + across * size, cy + along * size, cx + across2 * size, cy + along2 * size, thickness, clr);
				else
					DrawFormStroke(cgo.Surface, cx + dir * along * size, cy + across * size, cx + dir * along2 * size, cy + across2 * size, thickness, clr);
			};
			stroke(-0.5f, -1.0f, 0.5f, 0.0f);
			stroke(0.5f, 0.0f, -0.5f, 1.0f);
			return;
		}
		// draw selection highlight
		if (fHighlighted)
			{
				C4Application::Instance().pDraw->SetBlitMode(C4GFXBLIT_ADDITIVE);
				C4Application::Instance().GraphicsResource.fctButtonHighlightRound.DrawX(cgo.Surface, x0, y0, rcBounds.Wdt, rcBounds.Hgt);
				C4Application::Instance().pDraw->ResetBlitMode();
			}
		// draw the arrow - down if pressed
		int32_t iFctIdx = eDir;
		if (fDown) iFctIdx += Down;
		C4Application::Instance().GraphicsResource.fctBigArrows.GetPhase(iFctIdx).DrawX(cgo.Surface, x0, y0, rcBounds.Wdt, rcBounds.Hgt);
	}


	int32_t ArrowButton::GetDefaultWidth()
	{
		// default by gfx size
		return C4Application::Instance().GraphicsResource.fctBigArrows.Wdt;
	}

	int32_t ArrowButton::GetDefaultHeight()
	{
		// default by gfx size
		return C4Application::Instance().GraphicsResource.fctBigArrows.Hgt;
	}


// --------------------------------------------------------
// FacetButton

	FacetButton::FacetButton(const C4Facet &rBaseFct, const C4Facet &rHighlightFct, const FLOAT_RECT &rtfBounds, char cHotkey)
			: Button("", C4Rect(rtfBounds)), fctBase(rBaseFct), fctHighlight(rHighlightFct), dwTextClrInact(0x7f000000), dwTextClrAct(0xff000000), rcfDrawBounds(rtfBounds), pFont(nullptr), fFontZoom(1.0f)
	{
		// ctor
		this->cHotkey = cHotkey;
		iTxtOffX=iTxtOffY=0;
		byTxtAlign=ALeft;
	}

	void FacetButton::DrawElement(C4TargetFacet &cgo)
	{
		// get drawing bounds
		float x0 = rcfDrawBounds.left + cgo.TargetX, y0 = rcfDrawBounds.top + cgo.TargetY;
		// draw button or highlight facet
		uint32_t dwTextClr;
		if ((HasDrawFocus() || (fMouseOver && IsInActiveDlg(false))) && fEnabled)
		{
			fctHighlight.DrawXFloat(cgo.Surface, x0, y0, rcfDrawBounds.right-rcfDrawBounds.left, rcfDrawBounds.bottom-rcfDrawBounds.top);
			dwTextClr = dwTextClrAct;
		}
		else
		{
			fctBase.DrawXFloat(cgo.Surface, x0, y0, rcfDrawBounds.right-rcfDrawBounds.left, rcfDrawBounds.bottom-rcfDrawBounds.top);
			dwTextClr = dwTextClrInact;
		}
		// draw caption text
		if (!sText.empty())

		{
			CStdFont *pUseFont = pFont ? pFont : &(C4Application::Instance().GraphicsResource.GetFontByHeight(rcBounds.Hgt, &fFontZoom));
			C4Application::Instance().pDraw->TextOut(sText.c_str(), *pUseFont, fFontZoom, cgo.Surface, (int)(x0+iTxtOffX), (int)(y0+iTxtOffY), dwTextClr, byTxtAlign, true);
		}
		/*
		if (fEnabled) if (fMouseOver && IsInActiveDlg(false))
		  {
		  Application.pDraw->SetBlitMode(C4GFXBLIT_ADDITIVE);
		  GetRes()->fctButtonHighlight.DrawXFloat(cgo.Surface, x0, y0, rcfDrawBounds.right-rcfDrawBounds.left, rcfDrawBounds.bottom-rcfDrawBounds.top);
		  Application.pDraw->ResetBlitMode();
		  }*/
	}


} // end of namespace

