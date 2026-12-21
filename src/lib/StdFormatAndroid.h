/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#ifndef INC_StdFormatAndroid
#define INC_StdFormatAndroid

// Android NDK compatibility shim: the NDK's libc++ omits std::format for the
// API levels we target (it guards the header with _LIBCPP_HAS_NO_INCOMPLETE_FORMAT).
// Provide the subset the engine uses -- {} , {:x} , {:0N} and {:.Nf}
// placeholders for string, integral, enum and floating point arguments.
// The shim activates only when the standard library actually lacks
// std::format and disables itself automatically once the NDK provides it.

#include <cstdio>
#include <string>
#include <string_view>
#include <type_traits>

#if defined(OC_PLATFORM_ANDROID) && defined(_LIBCPP_HAS_NO_INCOMPLETE_FORMAT)

namespace std {
namespace __oc_format_detail {

inline void append_value(std::string &out, std::string_view, const std::string &value)
{
	out += value;
}
inline void append_value(std::string &out, std::string_view, std::string_view value)
{
	out.append(value);
}
inline void append_value(std::string &out, std::string_view, const char *value)
{
	out += value ? value : "(null)";
}
inline void append_value(std::string &out, std::string_view, char *value)
{
	out += value ? value : "(null)";
}
inline void append_value(std::string &out, std::string_view, char value)
{
	out += value;
}
inline void append_value(std::string &out, std::string_view, bool value)
{
	out += value ? "true" : "false";
}

// Parse the placeholder spec (text between ':' and '}'):
//   "x"     -> hexadecimal
//   "0N"    -> zero-padded decimal width N
//   ".Nf"   -> fixed floating point with N decimals
struct Spec
{
	int width = 0;
	int precision = -1;
	bool hex = false;
	bool fixed = false;
};

inline Spec parse_spec(std::string_view spec)
{
	Spec result;
	if (spec.empty()) return result;
	if (spec.find('x') != std::string_view::npos)
	{
		result.hex = true;
		return result;
	}
	const auto dot = spec.find('.');
	if (dot != std::string_view::npos)
	{
		result.fixed = true;
		// digits between '.' and 'f'
		int precision = 0;
		for (size_t i = dot + 1; i < spec.size() && spec[i] >= '0' && spec[i] <= '9'; ++i)
			precision = precision * 10 + (spec[i] - '0');
		result.precision = precision;
		return result;
	}
	if (spec[0] == '0')
	{
		for (size_t i = 1; i < spec.size() && spec[i] >= '0' && spec[i] <= '9'; ++i)
			result.width = result.width * 10 + (spec[i] - '0');
	}
	return result;
}

template<typename T>
void append_value(std::string &out, std::string_view spec_text, const T &value)
{
	const Spec spec = parse_spec(spec_text);
	char buf[64];
	if constexpr (std::is_enum_v<T>)
	{
		using U = std::underlying_type_t<T>;
		append_value(out, spec_text, static_cast<U>(value));
	}
	else if constexpr (std::is_integral_v<T>)
	{
		if constexpr (std::is_signed_v<T>)
		{
			const long long v = static_cast<long long>(value);
			if (spec.hex)
				std::snprintf(buf, sizeof(buf), "%llx", v);
			else if (spec.width > 0)
				std::snprintf(buf, sizeof(buf), "%0*lld", spec.width, v);
			else
				std::snprintf(buf, sizeof(buf), "%lld", v);
		}
		else
		{
			const unsigned long long v = static_cast<unsigned long long>(value);
			if (spec.hex)
				std::snprintf(buf, sizeof(buf), "%llx", v);
			else if (spec.width > 0)
				std::snprintf(buf, sizeof(buf), "%0*llu", spec.width, v);
			else
				std::snprintf(buf, sizeof(buf), "%llu", v);
		}
		out += buf;
	}
	else if constexpr (std::is_floating_point_v<T>)
	{
		const double v = static_cast<double>(value);
		if (spec.fixed)
			std::snprintf(buf, sizeof(buf), "%.*f", spec.precision, v);
		else
			std::snprintf(buf, sizeof(buf), "%g", v);
		out += buf;
	}
	else
	{
		static_assert(sizeof(T) == 0, "std::format shim: unsupported argument type");
	}
}

inline void format_into(std::string &out, std::string_view fmt)
{
	out.append(fmt);
}

template<typename T, typename... Rest>
void format_into(std::string &out, std::string_view fmt, const T &value, const Rest &...rest)
{
	const auto open = fmt.find('{');
	if (open == std::string_view::npos)
	{
		out.append(fmt);
		return;
	}
	const auto close = fmt.find('}', open);
	if (close == std::string_view::npos)
	{
		out.append(fmt);
		return;
	}
	out.append(fmt.substr(0, open));
	std::string_view spec;
	if (open + 1 < close && fmt[open + 1] == ':')
		spec = fmt.substr(open + 2, close - open - 2);
	append_value(out, spec, value);
	format_into(out, fmt.substr(close + 1), rest...);
}

} // namespace __oc_format_detail

template<typename... Args>
std::string format(std::string_view fmt, const Args &...args)
{
	std::string out;
	__oc_format_detail::format_into(out, fmt, args...);
	return out;
}

} // namespace std

#endif // defined(OC_PLATFORM_ANDROID) && defined(_LIBCPP_HAS_NO_INCOMPLETE_FORMAT)

#endif // INC_StdFormatAndroid
