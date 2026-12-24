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
#include "graphics/C4PictureBuffer.h"

#include "game/C4Application.h"
#include "graphics/C4DrawGL.h"

#ifndef USE_CONSOLE

#include <cstring>

namespace
{
GLuint CompileShader(GLenum type, const std::string &source)
{
	const GLuint shader = glCreateShader(type);
	const char *text = source.c_str();
	glShaderSource(shader, 1, &text, nullptr);
	glCompileShader(shader);
	GLint success = 0;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
	if (success) return shader;
	char message[1024] = "";
	glGetShaderInfoLog(shader, sizeof(message), nullptr, message);
	LogF("ERROR: Screen shader: %s", message);
	glDeleteShader(shader);
	return 0;
}
}

bool C4PictureBuffer::CreateProgram()
{
	// The first context is selected before CStdGL::IsGLES is known.
	const auto *const version = reinterpret_cast<const char *>(glGetString(GL_VERSION));
	const bool is_gles = version && std::strstr(version, "OpenGL ES");
	const std::string header = is_gles ? "#version 300 es\nprecision highp float;\n" : "#version 150\n";
	// One triangle that covers the screen
	const GLuint vertex = CompileShader(GL_VERTEX_SHADER, header + R"(
		uniform vec3 pictureX, pictureY;
		out vec2 position;
		void main()
		{
			vec2 corner = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
			gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
			vec3 screen = vec3(corner.x, 1.0 - corner.y, 1.0);
			position = vec2(dot(pictureX, screen), 1.0 - dot(pictureY, screen));
		})");
	const GLuint fragment = CompileShader(GL_FRAGMENT_SHADER, header + R"(
		uniform sampler2D picture;
		in vec2 position;
		out vec4 color;
		void main()
		{
			color = position.y < 0.0 ? vec4(0.0, 0.0, 0.0, 1.0) : vec4(texture(picture, position).rgb, 1.0);
		})");
	if (vertex && fragment)
	{
		program = glCreateProgram();
		glAttachShader(program, vertex);
		glAttachShader(program, fragment);
		glLinkProgram(program);
		GLint success = 0;
		glGetProgramiv(program, GL_LINK_STATUS, &success);
		if (!success)
		{
			glDeleteProgram(program);
			program = 0;
		}
	}
	if (vertex) glDeleteShader(vertex);
	if (fragment) glDeleteShader(fragment);
	if (!program) return false;
	uniform_x = glGetUniformLocation(program, "pictureX");
	uniform_y = glGetUniformLocation(program, "pictureY");
	glUseProgram(program);
	glUniform1i(glGetUniformLocation(program, "picture"), 0);
	glUseProgram(0);
	glGenVertexArrays(1, &vertex_array);
	return true;
}

bool C4PictureBuffer::Create()
{
	if (!program && !CreateProgram()) return false;
	glGenTextures(1, &color);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, color);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
	// The glass effects shrink the picture; on the screen, each pixel is shown as it is.
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
	glBindTexture(GL_TEXTURE_2D, 0);
	// iOS presents the renderbuffer that is bound.
	GLint previous = 0;
	glGetIntegerv(GL_RENDERBUFFER_BINDING, &previous);
	glGenRenderbuffers(1, &depth);
	glBindRenderbuffer(GL_RENDERBUFFER, depth);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
	glBindRenderbuffer(GL_RENDERBUFFER, previous);
	glGenFramebuffers(1, &framebuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
	return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

bool C4PictureBuffer::Bind(int new_width, int new_height)
{
	if (new_width <= 0 || new_height <= 0) return false;
	if (framebuffer && (width != new_width || height != new_height)) Clear();
	if (!framebuffer)
	{
		if (failed) return false;
		width = new_width;
		height = new_height;
		if (!Create())
		{
			Log("ERROR: The picture for the screen could not be created.");
			Clear();
			failed = true;
			return false;
		}
	}
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
	return true;
}

void C4PictureBuffer::Present(unsigned int window_framebuffer, int screen_width, int screen_height, const Placement &placement)
{
	if (!framebuffer) return;
#ifndef OC_PLATFORM_GLES
	if (C4Application::Instance().pGL->IsGLES)
#endif
	{
		// The graphics chip does not need to write the depth to the memory.
		const GLenum attachment = GL_DEPTH_ATTACHMENT;
		glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &attachment);
	}
	glBindFramebuffer(GL_FRAMEBUFFER, window_framebuffer);
	glViewport(0, 0, screen_width, screen_height);
	glDisable(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_CULL_FACE);
	glUseProgram(program);
	glUniform3fv(uniform_x, 1, placement.x);
	glUniform3fv(uniform_y, 1, placement.y);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, color);
	glBindVertexArray(vertex_array);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glBindVertexArray(0);
	glBindTexture(GL_TEXTURE_2D, 0);
	glUseProgram(0);
	glEnable(GL_BLEND);
}

void C4PictureBuffer::Clear()
{
	if (framebuffer) glDeleteFramebuffers(1, &framebuffer);
	if (color) glDeleteTextures(1, &color);
	if (depth) glDeleteRenderbuffers(1, &depth);
	if (vertex_array) glDeleteVertexArrays(1, &vertex_array);
	if (program) glDeleteProgram(program);
	framebuffer = color = depth = vertex_array = program = 0;
	width = height = 0;
	failed = false;
}

#endif // USE_CONSOLE
