#pragma once
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>






/*
	Writes lines to DeadByDaylight.log.

	The game doesn't record anything before it is initialized, but the first sound banks load earlier. Until then the
	lines are kept, and written when the log is ready.
*/
class Log
{
private:
	static inline std::mutex mutex;            /* Wwise calls back on a thread of its own. */
	static inline std::string earlyLines;
	static inline bool isGameLogReady = false;


public:
	/* Without "[DBDMementoMori]" and without a line break. */
	static void Write(const char* format, ...);

	/* Call once, as soon as the game is initialized. */
	static void Start();
};
