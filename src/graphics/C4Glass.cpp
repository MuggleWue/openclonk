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

#include "C4Include.h"
#include "C4ForbidLibraryCompilation.h"
#include "graphics/C4Glass.h"

#include "config/C4Config.h"
#include "game/C4Application.h"
#include "game/C4PerformanceMonitor.h"
#include "graphics/C4Draw.h"
#include "graphics/C4DrawGL.h"
#include "graphics/C4Shader.h"
#include "graphics/C4Surface.h"

#ifndef USE_CONSOLE

namespace
{
// Further layers of a frame share the last backdrop.
constexpr int MaxLayers = 4;
// Every capture copies the whole screen and makes a tile-based GPU flush its
// tiles. The blur hides that a backdrop is one frame old, so each layer only
// takes a new one in every second frame, in turn with the layer below.
constexpr unsigned int CaptureInterval = 2;

enum BlurUniforms { BU_Source, BU_Texel, BU_Upsample, BU_Count };
enum GlassUniforms { GU_Backdrop, GU_Rect, GU_Clip, GU_Target, GU_Tint, GU_Rim, GU_Shape, GU_Mode, GU_Count };

const char *BlurVertex = R"(
	vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
	gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
	uv = p;
)";

// Dual filter blur: averages while shrinking, tent filter while growing.
const char *BlurFragment = R"(
	vec3 c;
	if (upsample > 0.5)
	{
		c  = texture(source, uv + vec2(-2.0, 0.0) * texel).rgb;
		c += texture(source, uv + vec2( 2.0, 0.0) * texel).rgb;
		c += texture(source, uv + vec2(0.0, -2.0) * texel).rgb;
		c += texture(source, uv + vec2(0.0,  2.0) * texel).rgb;
		c += texture(source, uv + vec2(-1.0, -1.0) * texel).rgb * 2.0;
		c += texture(source, uv + vec2( 1.0, -1.0) * texel).rgb * 2.0;
		c += texture(source, uv + vec2(-1.0,  1.0) * texel).rgb * 2.0;
		c += texture(source, uv + vec2( 1.0,  1.0) * texel).rgb * 2.0;
		c /= 12.0;
	}
	else
	{
		c  = texture(source, uv + vec2(-1.0, -1.0) * texel).rgb;
		c += texture(source, uv + vec2( 1.0, -1.0) * texel).rgb;
		c += texture(source, uv + vec2(-1.0,  1.0) * texel).rgb;
		c += texture(source, uv + vec2( 1.0,  1.0) * texel).rgb;
		c *= 0.25;
	}
	fragColor = vec4(c, 1.0);
)";

// The quad is larger than the surface by the reach of its shadow.
const char *GlassVertex = R"(
	vec2 corner = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));
	pos = rect.xy - shape.y + corner * (rect.zw + 2.0 * shape.y);
	vec2 ndc = (pos - clip.xy) / clip.zw * 2.0 - 1.0;
	gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
)";

const char *GlassFragment = R"(
	vec2 halfSize = rect.zw * 0.5;
	vec2 p = pos - rect.xy - halfSize;
	float radius = shape.x;
	vec2 q = abs(p) - halfSize + radius;
	float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
	float cover = clamp(0.5 - d, 0.0, 1.0);

	// Outward normal of the bevelled edge.
	vec2 side = vec2(p.x < 0.0 ? -1.0 : 1.0, p.y < 0.0 ? -1.0 : 1.0);
	vec2 n = (q.x > 0.0 && q.y > 0.0) ? normalize(q) * side
		: (q.x > q.y ? vec2(side.x, 0.0) : vec2(0.0, side.y));
	float band = max(shape.z, 1.0);
	float edge = clamp(1.0 + d / band, 0.0, 1.0);
	float bend = edge * edge * edge;
	float light = dot(n, normalize(vec2(-0.55, -0.83)));
	light = light > 0.0 ? light * light : light * light * 0.45;

	vec3 color = tint.rgb;
	float alpha = tint.a;
	if (mode.x > 0.5)
	{
		// The curved edge bends the view inwards; colours split slightly.
		vec2 at = pos - n * bend * band * 1.6;
		vec2 split = n * bend * band * 0.14;
		vec2 flip = vec2(1.0, -1.0);
		vec2 base = vec2(0.0, 1.0);
		vec3 back;
		back.r = texture(backdrop, base + flip * (at - split) / target).r;
		back.g = texture(backdrop, base + flip * at / target).g;
		back.b = texture(backdrop, base + flip * (at + split) / target).b;
		float grey = dot(back, vec3(0.299, 0.587, 0.114));
		back = max(mix(vec3(grey), back, 1.35), 0.0);
		color = mix(back, tint.rgb, tint.a);
		// White text has to stay readable over snow and sky.
		float lum = dot(color, vec3(0.299, 0.587, 0.114));
		color *= 1.0 - 0.45 * smoothstep(0.30, 0.85, lum);
		alpha = 1.0;
	}

	// Sheen towards the top, lit rim, glow inside the bevel.
	float down = clamp((p.y + halfSize.y) / rect.w, 0.0, 1.0);
	float rimWidth = shape.w;
	float ring = smoothstep(-rimWidth - 0.75, -rimWidth * 0.35, d);
	float gloss = clamp(ring * (0.24 + 0.76 * light) * rim.a + bend * light * 0.12 * rim.a
		+ (1.0 - down) * 0.05 * min(1.0, tint.a * 4.0), 0.0, 1.0);
	float body = alpha + gloss * (1.0 - alpha);
	color = body > 0.0 ? mix(color * alpha, rim.rgb, gloss) / max(alpha * (1.0 - gloss) + gloss, 0.001) : color;
	body *= cover;

	// Soft shadow below; only visible outside.
	float shade = 0.0;
	if (shape.y > 0.0)
	{
		vec2 sq = abs(p - vec2(0.0, shape.y * 0.3)) - halfSize + radius;
		float sd = length(max(sq, 0.0)) + min(max(sq.x, sq.y), 0.0) - radius;
		float fall = clamp(1.0 - sd / (shape.y * 0.7), 0.0, 1.0);
		shade = 0.30 * fall * fall * (1.0 - cover);
	}
	float total = body + shade * (1.0 - body);
	if (total <= 0.002) discard;
	fragColor = vec4(color * body / total, total * mode.y);
)";
}

struct C4GlassRenderer::Impl
{
	struct Texture
	{
		GLuint id{0};
		int wdt{0}, hgt{0};
	};
	enum { Copy, Down4, Down8, Down16, Up8, Up4, TextureCount = Up4 + MaxLayers }; // one Up4 for each layer

	C4Shader blur, glass;
	Texture textures[TextureCount];
	unsigned int vao{0};
	int screen_wdt{0}, screen_hgt{0}; // that the textures are made for
	bool failed{false};
	bool stale{true};
	int layer{-1};         // that is being drawn, -1 before the first backdrop of a frame
	unsigned int frame{0};
	unsigned int captured[MaxLayers]{}; // frame of the last capture, 0 if there is none

	bool Prepare();
	void Resize(int wdt, int hgt);
	void Allocate(Texture &texture, int wdt, int hgt);
	void Pass(const Texture &from, const Texture &to, bool upsample);
	bool Capture(C4Surface *target);
	void FreeTextures();
};

bool C4GlassRenderer::Impl::Prepare()
{
	if (failed) return false;
	if (vao) return true;
	auto *gl = C4Application::Instance().pGL;
	const char *no_attributes[] = {nullptr};

	blur.AddVertexSlice(-1, "out vec2 uv;\n");
	blur.AddVertexSlice(C4Shader_Vertex_PositionPos, BlurVertex);
	blur.AddFragmentSlice(-1, "in vec2 uv;\nout vec4 fragColor;\nuniform sampler2D source;\nuniform vec2 texel;\nuniform float upsample;\n");
	blur.AddFragmentSlice(C4Shader_PositionColor, BlurFragment);
	const char *blur_uniforms[BU_Count + 1] = {"source", "texel", "upsample", nullptr};

	const char *shared = "uniform vec4 rect;\nuniform vec4 shape;\n";
	glass.AddVertexSlice(-1, "out vec2 pos;\nuniform vec4 clip;\n");
	glass.AddVertexSlice(-1, shared);
	glass.AddVertexSlice(C4Shader_Vertex_PositionPos, GlassVertex);
	glass.AddFragmentSlice(-1, "in vec2 pos;\nout vec4 fragColor;\nuniform sampler2D backdrop;\nuniform vec2 target;\nuniform vec4 tint;\nuniform vec4 rim;\nuniform vec2 mode;\n");
	glass.AddFragmentSlice(-1, shared);
	glass.AddFragmentSlice(C4Shader_PositionColor, GlassFragment);
	const char *glass_uniforms[GU_Count + 1] = {"backdrop", "rect", "clip", "target", "tint", "rim", "shape", "mode", nullptr};

	if (!blur.Init("glassBlur", blur_uniforms, no_attributes) || !glass.Init("glass", glass_uniforms, no_attributes))
	{
		Log("WARNING: Could not load the glass shaders. Menus are drawn without blur.");
		failed = true;
		return false;
	}
	vao = gl->GenVAOID();
	return true;
}

void C4GlassRenderer::Impl::FreeTextures()
{
	for (auto &texture : textures)
	{
		if (texture.id) glDeleteTextures(1, &texture.id);
		texture = Texture();
	}
	screen_wdt = screen_hgt = 0;
	std::fill(std::begin(captured), std::end(captured), 0);
	stale = true;
}

void C4GlassRenderer::Impl::Resize(int wdt, int hgt)
{
	if (screen_wdt == wdt && screen_hgt == hgt) return;
	FreeTextures();
	screen_wdt = wdt;
	screen_hgt = hgt;
	const int divisors[Up4 + 1] = {1, 4, 8, 16, 8, 4};
	// Copy is as large as the screen and only made if it is needed.
	for (int i = Down4; i < TextureCount; ++i)
	{
		const int divisor = divisors[std::min<int>(i, Up4)];
		Allocate(textures[i], std::max(1, wdt / divisor), std::max(1, hgt / divisor));
	}
}

void C4GlassRenderer::Impl::Allocate(Texture &texture, int wdt, int hgt)
{
	texture.wdt = wdt;
	texture.hgt = hgt;
	glGenTextures(1, &texture.id);
	glBindTexture(GL_TEXTURE_2D, texture.id);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, wdt, hgt, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	// No mipmaps are ever provided.
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
}

void C4GlassRenderer::Impl::Pass(const Texture &from, const Texture &to, bool upsample)
{
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, to.id, 0);
	glViewport(0, 0, to.wdt, to.hgt);
	C4ShaderCall call(&blur);
	call.Start();
	call.AllocTexUnit(BU_Source);
	glBindTexture(GL_TEXTURE_2D, from.id);
	call.SetUniform2f(BU_Texel, 1.0f / from.wdt, 1.0f / from.hgt);
	call.SetUniform1f(BU_Upsample, upsample ? 1.0f : 0.0f);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	call.Finish();
}

bool C4GlassRenderer::Impl::Capture(C4Surface *target)
{
	if (!stale) return true;
	if (layer == MaxLayers - 1) return true;
	auto *gl = C4Application::Instance().pGL;
	gl->FlushSprites();
	Resize(target->Wdt, target->Hgt);
	++layer;
	stale = false;
	const unsigned int age = frame - captured[layer];
	if (captured[layer] && (age < CaptureInterval || (age == CaptureInterval && (frame + layer) % CaptureInterval)))
		return true;

	GLint previous = 0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous);
	Texture screen;
	if (const C4PictureBuffer *picture = gl->LeavePicture(previous))
		screen = {picture->GetTexture(), picture->GetWidth(), picture->GetHeight()};
	else
	{
		// Copies from the current framebuffer; the driver resolves multisampling.
		if (!textures[Copy].id) Allocate(textures[Copy], target->Wdt, target->Hgt);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, textures[Copy].id);
		glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, textures[Copy].wdt, textures[Copy].hgt);
		screen = textures[Copy];
	}

	// Framebuffers are not shared between contexts, so do not keep one.
	GLuint framebuffer = 0;
	glGenFramebuffers(1, &framebuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textures[Down4].id, 0);
	const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
	if (complete)
	{
		GLuint array;
		gl->GetVAO(vao, array);
		glBindVertexArray(array);
		glDisable(GL_BLEND);
		Pass(screen, textures[Down4], false);
		Pass(textures[Down4], textures[Down8], false);
		Pass(textures[Down8], textures[Down16], false);
		Pass(textures[Down16], textures[Up8], true);
		Pass(textures[Up8], textures[Up4 + layer], true);
		glEnable(GL_BLEND);
		glBindVertexArray(0);
	}
	glBindFramebuffer(GL_FRAMEBUFFER, previous);
	glDeleteFramebuffers(1, &framebuffer);
	gl->UpdateClipper(); // restores the GL viewport
	if (!complete)
	{
		Log("WARNING: The glass blur is not supported by this graphics driver.");
		failed = true;
		return false;
	}
	captured[layer] = frame;
	return true;
}

C4GlassRenderer::C4GlassRenderer() : impl(std::make_unique<Impl>()) {}
C4GlassRenderer::~C4GlassRenderer() = default;

void C4GlassRenderer::BeginFrame()
{
	impl->stale = true;
	impl->layer = -1;
	if (!++impl->frame) ++impl->frame; // 0 means never
}

void C4GlassRenderer::BeginLayer()
{
	impl->stale = true;
}

bool C4GlassRenderer::Draw(C4Surface *target, float x, float y, float wdt, float hgt, const C4GlassStyle &style)
{
	auto *gl = C4Application::Instance().pGL;
	if (!gl || !target || wdt <= 0 || hgt <= 0) return false;
	C4PerformanceMonitor::Timer timer(C4PerformanceMonitor::Glass);
	if (!gl->PrepareRendering(target)) return true; // nothing can be drawn at all
	const C4Rect clip = gl->GetClipRect();
	if (clip.Wdt <= 0 || clip.Hgt <= 0) return true;
	if (!impl->Prepare()) return false;

	const float zoom = gl->Zoom;
	float x2 = x + wdt, y2 = y + hgt;
	gl->ApplyZoom(x, y);
	gl->ApplyZoom(x2, y2);
	wdt = x2 - x;
	hgt = y2 - y;
	// Do not blur or draw anything for surfaces that are scrolled out of view.
	if (x2 < clip.x || y2 < clip.y || x > clip.x + clip.Wdt || y > clip.y + clip.Hgt) return true;

	const bool backdrop = style.backdrop && C4Config::Active().Graphics.GlassEffects;
	if (backdrop && !impl->Capture(target)) return false;

	const auto channel = [](uint32_t color, int shift) { return ((color >> shift) & 0xff) / 255.0f; };
	uint32_t modulation = 0xffffffff;
	if (!gl->GetBlitModulation(modulation)) modulation = 0xffffffff;
	const float radius = std::min({style.radius * zoom, wdt / 2, hgt / 2});
	const float shadow = style.shadow ? std::min(18.0f * zoom, std::max(4.0f * zoom, hgt * 0.25f)) : 0.0f;
	float tint_alpha = channel(style.tint, 24);
	// Without a backdrop the tint has to provide the contrast on its own.
	if (style.backdrop && !backdrop) tint_alpha = std::max(tint_alpha, 0.86f);

	C4ShaderCall call(&impl->glass);
	call.Start();
	if (backdrop)
	{
		call.AllocTexUnit(GU_Backdrop);
		glBindTexture(GL_TEXTURE_2D, impl->textures[Impl::Up4 + std::max(impl->layer, 0)].id);
	}
	call.SetUniform4f(GU_Rect, x, y, wdt, hgt);
	call.SetUniform4f(GU_Clip, clip.x, clip.y, clip.Wdt, clip.Hgt);
	call.SetUniform2f(GU_Target, target->Wdt, target->Hgt);
	call.SetUniform4f(GU_Tint, channel(style.tint, 16), channel(style.tint, 8), channel(style.tint, 0), tint_alpha);
	call.SetUniform4f(GU_Rim, channel(style.rim, 16), channel(style.rim, 8), channel(style.rim, 0), channel(style.rim, 24));
	call.SetUniform4f(GU_Shape, radius, shadow, std::min({14.0f * zoom, wdt / 3, hgt / 3}), std::max(1.0f, 0.9f * zoom));
	call.SetUniform2f(GU_Mode, backdrop ? 1.0f : 0.0f, channel(modulation, 24));
	GLuint array;
	gl->GetVAO(impl->vao, array);
	glBindVertexArray(array);
	C4GLBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	glBindVertexArray(0);
	call.Finish();
	return true;
}

void C4GlassRenderer::ReleaseTextures()
{
	impl->FreeTextures();
}

void C4GlassRenderer::Clear()
{
	auto *gl = C4Application::Instance().pGL;
	impl->FreeTextures();
	impl->blur.Clear();
	impl->blur.ClearSlices();
	impl->glass.Clear();
	impl->glass.ClearSlices();
	if (impl->vao && gl) gl->FreeVAOID(impl->vao);
	impl->vao = 0;
	impl->failed = false;
}

#endif // USE_CONSOLE
