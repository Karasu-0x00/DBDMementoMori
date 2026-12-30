#pragma once
#include <cwctype>
#include <string>

#include "Windows.h"






/* The config files are UTF-8, the game and Windows use wide strings. */
class Text
{
public:
	static std::string WideToUtf8(const std::wstring& value);
	static std::wstring Utf8ToWide(const std::string& value);

	static std::wstring ToLower(std::wstring value);
	static std::wstring Trim(const std::wstring& value);       /* Spaces, TABs and line breaks. */
	static std::wstring Unquote(const std::wstring& value);
	static bool HasPrefix(const std::wstring& value, const std::wstring& lowerCasePrefix);
};
