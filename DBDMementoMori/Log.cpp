#include "Log.h"






void Log::Write(const char* format, ...)
{
	char message[4096] = {};

	va_list arguments;
	va_start(arguments, format);
	vsnprintf(message, sizeof(message), format, arguments);
	va_end(arguments);

	const std::lock_guard<std::mutex> lock(mutex);
	if (isGameLogReady == false)
	{
		earlyLines += std::string("[DBDMementoMori] ") + message + "\n";
		return;
	}

	printf("[DBDMementoMori] %s\n", message);
	fflush(stdout);
}

void Log::Start()
{
	const std::lock_guard<std::mutex> lock(mutex);
	fputs(earlyLines.c_str(), stdout);
	fflush(stdout);
	earlyLines.clear();
	isGameLogReady = true;
}
