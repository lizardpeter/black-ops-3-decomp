// Sys_Print in the enhanced build: the console text also goes to the debugger output (OutputDebugStringA), so a run
// without the console window (the Store build has none unless asked for) can be followed from outside the process.
#include <windows.h>

extern "C" void OutputDebugStringA(const char *lpOutputString);
extern void *s_wcdWindow;           // 159B812C8
extern unsigned long long s_mainThreadId;  // 1598047E0
void Conbuf_AppendText(const char *msg);

// 1423BF1A0
void Sys_Print(const char *msg)
{
	OutputDebugStringA(msg);
	if (s_wcdWindow && GetCurrentThreadId() == s_mainThreadId)
		Conbuf_AppendText(msg);
}
