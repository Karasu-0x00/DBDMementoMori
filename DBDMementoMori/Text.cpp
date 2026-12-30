#include "Text.h"






std::string Text::WideToUtf8(const std::wstring& value)
{
	if (value.empty())
		return std::string();

	const int length = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
	std::string result(static_cast<size_t>(length), '\0');
	WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), length, nullptr, nullptr);

	return result;
}

std::wstring Text::Utf8ToWide(const std::string& value)
{
	if (value.empty())
		return std::wstring();

	const int length = MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
	std::wstring result(static_cast<size_t>(length), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), length);

	return result;
}

std::wstring Text::ToLower(std::wstring value)
{
	for (wchar_t& character : value)
		character = static_cast<wchar_t>(std::towlower(character));

	return value;
}

std::wstring Text::Trim(const std::wstring& value)
{
	const size_t start = value.find_first_not_of(L" \t\r");
	if (start == std::wstring::npos)
		return std::wstring();

	return value.substr(start, value.find_last_not_of(L" \t\r") - start + 1);
}

std::wstring Text::Unquote(const std::wstring& value)
{
	if (value.size() >= 2 && value.front() == L'"' && value.back() == L'"')
		return Trim(value.substr(1, value.size() - 2));

	return value;
}

bool Text::HasPrefix(const std::wstring& value, const std::wstring& lowerCasePrefix)
{
	return ToLower(value.substr(0, lowerCasePrefix.size())) == lowerCasePrefix;
}
