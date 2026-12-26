// Store parser. PS4 places these routines in universal/q_parse.cpp.
#include "universal/com_parse.h"
#include "universal/sys_thread.h"
#include "qcommon/qcommon.h"

extern unsigned long long s_renderThreadId;
extern unsigned long long unk_159804830;
extern unsigned long long unk_159804838;
extern ParseThreadInfo g_parse[4];
extern const char s_parseEmptyString[];
static_assert(sizeof(ParseThreadInfo) == 0x4818, "ParseThreadInfo");

static unsigned long long ParseThreadId()
{
	if (!t_currentThreadId)
		t_currentThreadId = GetCurrentThreadId();
	return t_currentThreadId;
}

// 1423B2C80
ParseThreadInfo *Com_GetParseThreadInfo()
{
	if (ParseThreadId() == s_mainThreadId)
		return &g_parse[0];
	if (ParseThreadId() == s_renderThreadId)
		return &g_parse[1];
	if (ParseThreadId() == unk_159804830)
		return &g_parse[2];
	if (ParseThreadId() == unk_159804838)
		return &g_parse[3];
	return nullptr;
}

static void ResetParseInfo(parseInfo_t &info)
{
	info.lines = 1;
	info.ungetToken = false;
	info.spaceDelimited = true;
	info.keepStringQuotes = false;
	info.csv = false;
	info.negativeNumbers = false;
	info.numbers = true;
	info.extraWordCharacters = s_parseEmptyString;
	info.errorPrefix = s_parseEmptyString;
	info.warningPrefix = s_parseEmptyString;
	info.backup_lines = 0;
	info.backup_text = nullptr;
}

// 1423B2D70
void Com_InitParse()
{
	for (ParseThreadInfo &thread : g_parse)
		ResetParseInfo(thread.parseInfo[0]);
}

// 1423B2E80
void Com_BeginParseSession(const char *filename)
{
	ParseThreadInfo *thread = Com_GetParseThreadInfo();
	if (thread->parseInfoNum == 15)
		Com_Error_("", 0, ERR_DROP, "\x15" "Com_BeginParseSession: session overflow trying to parse %s\n", filename);
	parseInfo_t &info = thread->parseInfo[++thread->parseInfoNum];
	ResetParseInfo(info);
	info.parseFile = filename;
}

// 1423B30E0. CSV fields can include commas and doubled quotes within a quoted section.
const char *sub_1423B30E0(const char **data, int allowLineBreaks)
{
	ParseThreadInfo *thread = Com_GetParseThreadInfo();
	parseInfo_t &info = thread->parseInfo[thread->parseInfoNum];
	const char *p = *data;
	info.token[0] = 0;
	if (!allowLineBreaks && (*p == '\r' || *p == '\n'))
		return info.token;
	while (*p == '\r' || *p == '\n')
		++p;
	thread->prevTokenPos = thread->tokenPos;
	thread->tokenPos = p;
	int len = 0;
	while (*p && *p != ',' && *p != '\n')
	{
		if (*p == '"')
		{
			++p;
			for (;;)
			{
				if (*p == '"')
				{
					++p;
					if (*p != '"')
						break;
				}
				if (len < 1023)
					info.token[len++] = *p;
				++p;
			}
		}
		else
		{
			if (*p != '\r' && len < 1023)
				info.token[len++] = *p;
			++p;
		}
	}
	if (*p == ',')
		++p;
	*data = *p || len ? p : nullptr;
	info.token[len] = 0;
	return info.token;
}
