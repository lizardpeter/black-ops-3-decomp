// Store parser. PS4 places these routines in universal/q_parse.cpp.
#include "universal/com_parse.h"
#include "universal/q_shared.h"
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

extern const char *const s_parsePunctuation[];

static bool Digit(char c)
{
	return c >= '0' && c <= '9';
}

static bool Letter(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static bool Extra(const parseInfo_t &info, char c)
{
	if (info.extraWordCharacters)
		for (const char *p = info.extraWordCharacters; *p; ++p)
			if (*p == c)
				return true;
	return false;
}

// 1423B3240
const char *Com_ParseExt(const char **data, int allowLineBreaks)
{
	ParseThreadInfo *thread = Com_GetParseThreadInfo();
	parseInfo_t &info = thread->parseInfo[thread->parseInfoNum];
	const char *p = *data;
	info.token[0] = 0;
	info.tokenType = 0;
	if (!p)
		return info.token;
	info.backup_lines = info.lines;
	info.backup_text = p;
	if (info.csv)
		return sub_1423B30E0(data, allowLineBreaks);

	for (;;)
	{
		int newlines = 0;
		while (*p <= ' ')
		{
			if (!*p)
			{
				*data = nullptr;
				return info.token;
			}
			if (*p++ == '\n')
				++newlines;
		}
		if (newlines && !allowLineBreaks)
			return info.token;
		info.lines += newlines;
		if (p[0] == '/' && p[1] == '/')
		{
			while (*p && *p != '\n')
				++p;
		}
		else if (p[0] == '/' && p[1] == '*')
		{
			while (*p && !(p[0] == '*' && p[1] == '/'))
				if (*p++ == '\n')
					++info.lines;
			if (*p)
				p += 2;
		}
		else
			break;
	}

	thread->prevTokenPos = thread->tokenPos;
	thread->tokenPos = p;
	int len = 0;
	auto append = [&](char c) {
		if (len < 1023)
			info.token[len++] = c;
	};
	if (*p == '"')
	{
		info.tokenType = 2;
		if (info.keepStringQuotes)
			append('"');
		++p;
		for (;;)
		{
			char c = *p++;
			if (c == '\\' && (*p == '"' || *p == '\\'))
				c = *p++;
			else if (!c || c == '"')
				break;
			else if (*p == '\n')
				++info.lines;
			append(c);
		}
		if (info.keepStringQuotes)
			info.token[len++] = '"';
	}
	else if ((unsigned char)*p == 255)
	{
		info.tokenType = 4;
		++p;
		while (*p && (unsigned char)*p != 255)
			append(*p++);
		++p;
	}
	else if (info.spaceDelimited)
	{
		do
			append(*p++);
		while (*p > ' ');
	}
	else if (info.numbers && (Digit(*p) || ((*p == '.' || (*p == '-' && info.negativeNumbers)) && Digit(p[1]))))
	{
		info.tokenType = 1;
		do
			append(*p++);
		while (Digit(*p) || *p == '.');
		if (*p == 'e' || *p == 'E')
		{
			append(*p++);
			if (*p == '+' || *p == '-')
				append(*p++);
			do
				append(*p++);
			while (Digit(*p));
		}
	}
	else if (Letter(*p) || *p == '/' || *p == '\\' || Extra(info, *p))
	{
		info.tokenType = 3;
		do
			append(*p++);
		while (Letter(*p) || Digit(*p) || Extra(info, *p));
	}
	else
	{
		info.tokenType = 5;
		for (const char *const *item = s_parsePunctuation; *item; ++item)
		{
			int i = 0;
			while ((*item)[i] && p[i] == (*item)[i])
				++i;
			if (!(*item)[i])
			{
				while (i--)
					append(*p++);
				break;
			}
		}
		if (!len)
			append(*p++);
	}
	info.token[len] = 0;
	*data = p;
	return info.token;
}

// 1423B3750
const char *Com_Parse(const char **data)
{
	ParseThreadInfo *thread = Com_GetParseThreadInfo();
	parseInfo_t &info = thread->parseInfo[thread->parseInfoNum];
	if (info.ungetToken)
	{
		info.ungetToken = false;
		*data = info.backup_text;
		info.lines = info.backup_lines;
	}
	return Com_ParseExt(data, 1);
}

// 1423B37B0
const char *Com_ParseOnLine(const char **data)
{
	ParseThreadInfo *thread = Com_GetParseThreadInfo();
	parseInfo_t &info = thread->parseInfo[thread->parseInfoNum];
	if (info.ungetToken)
	{
		info.ungetToken = false;
		if (!info.spaceDelimited)
			return info.token;
		*data = info.backup_text;
		info.lines = info.backup_lines;
	}
	return Com_ParseExt(data, 0);
}

// 1423B3820
const char *Com_ParseRestOfLine(const char **data)
{
	char *line = Com_GetParseThreadInfo()->line;
	line[0] = 0;
	for (;;)
	{
		const char *token = Com_ParseOnLine(data);
		if (!*token)
			return line;
		if (*line)
			I_strcat(line, 1024, " ");
		I_strcat(line, 1024, token);
	}
}
