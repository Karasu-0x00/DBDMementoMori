#include "Readme.h"






bool Readme::Ensure(const std::filesystem::path& folderPath)
{
	const std::filesystem::path readmePath = folderPath / L"README.txt";
	const std::string readmeName = Text::WideToUtf8(readmePath.wstring());

	std::ifstream existingFile(readmePath, std::ios::binary);
	const bool isExisting = existingFile.is_open();
	std::string firstLine;
	std::getline(existingFile, firstLine);
	existingFile.close();
	if (Text::WideToUtf8(Text::Trim(Text::Utf8ToWide(firstLine))) == versionLine)
		return true;

	std::error_code errorCode;
	std::filesystem::create_directories(folderPath, errorCode);

	std::ofstream file(readmePath, std::ios::binary | std::ios::trunc);
	file << versionLine << "\r\n" << text;
	for (const std::string line : AudioEventList::lines)
		file << (line[0] == '[' ? "\r\n  " : "    ") << line << "\r\n";

	file.close();
	if (file.fail())
	{
		Log::Write("Couldn't write \"%s\"", readmeName.c_str());
		return false;
	}

	Log::Write("%s \"%s\"", isExisting ? "Updated" : "Created", readmeName.c_str());
	return true;
}
