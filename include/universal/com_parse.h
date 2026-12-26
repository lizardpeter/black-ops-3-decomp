// universal/com_parse.h: the engine's text parser, as far as reconstructed code uses it. The layouts are
// PS4_Beta_Release's debug types (parseInfo_t, ParseThreadInfo), which the Store build's inlined uses match (token at 0,
// lines 0x404, ungetToken 0x408, backup_lines 0x428, backup_text 0x430, 0x440 bytes; parseInfoNum at 0x4400).
#pragma once

struct parseInfo_t
{
	char token[1024];
	int tokenType;
	int lines;
	bool ungetToken;
	bool spaceDelimited;
	bool keepStringQuotes;
	bool csv;
	bool negativeNumbers;
	bool numbers;
	const char *extraWordCharacters;
	const char *errorPrefix;
	const char *warningPrefix;
	int backup_lines;
	const char *backup_text;
	const char *parseFile;
};
static_assert(sizeof(parseInfo_t) == 0x440, "parseInfo_t");
static_assert(__builtin_offsetof(parseInfo_t, ungetToken) == 0x408 &&
                  __builtin_offsetof(parseInfo_t, backup_lines) == 0x428 &&
                  __builtin_offsetof(parseInfo_t, backup_text) == 0x430,
              "parseInfo_t fields");

struct ParseThreadInfo
{
	parseInfo_t parseInfo[16];
	int parseInfoNum;
	const char *tokenPos;
	const char *prevTokenPos;
	char line[1024];
};
static_assert(__builtin_offsetof(ParseThreadInfo, parseInfoNum) == 0x4400, "ParseThreadInfo");

void Com_BeginParseSession(const char *filename);  // 1423B2E80
ParseThreadInfo *Com_GetParseThreadInfo();         // 1423B2C80
const char *Com_ParseExt(const char **data_p, int allowLineBreaks);  // 1423B3240
void Com_InitParse();
const char *sub_1423B30E0(const char **data, int allowLineBreaks);
const char *Com_Parse(const char **data);
const char *Com_ParseOnLine(const char **data);
const char *Com_ParseRestOfLine(const char **data);
