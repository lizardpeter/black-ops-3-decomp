// qcommon/cmd.h (reconstructed: only what reconstructed code uses so far)
#pragma once

// CmdArgs, as the PS4 lays it out: a stack of tokenized command lines (one level per nesting)
struct CmdArgs
{
	int nesting;               // 0x00: the current level, -1 when empty
	int localClientNum[8];     // 0x04
	int controllerIndex[8];    // 0x24
	int argshift[8];           // 0x44
	int argc[8];               // 0x64
	const char **argv[8];      // 0x88
	unsigned char pools[0x3000];  // 0xC8: text and argv pools
	int usedTextPool[8];       // 0x30C8
	int totalUsedArgvPool;     // 0x30E8
	int totalUsedTextPool;     // 0x30EC
};
static_assert(__builtin_offsetof(CmdArgs, argc) == 0x64, "argc");
static_assert(__builtin_offsetof(CmdArgs, argv) == 0x88, "argv");
static_assert(__builtin_offsetof(CmdArgs, usedTextPool) == 0x30C8, "usedTextPool");
static_assert(__builtin_offsetof(CmdArgs, totalUsedArgvPool) == 0x30E8, "totalUsedArgvPool");

enum { CMD_MAX_ARGV_POOL = 0x200 };

// The thread's TLSData (Sys_GetTLS on the PS4); only the command arguments are used here
struct TLSData
{
	unsigned char unknown00[0x18];
	CmdArgs *cmdArgs;          // 0x18
};
extern __declspec(thread) TLSData *t_tlsData;  // 142FB1738: TLS offset 0x2E8

// 142205D10: push a level and tokenize text into it (the PS4's Cmd_TokenizeStringKernel; the Store build's core
// tokenizer is 142205900)
void sub_142205D10(int localClientNum, int controllerIndex, const char *text, int maxTokens, bool evalExpressions,
                   CmdArgs *args);

// Cmd_EndTokenizedString, inlined where it is used: pop the current level
inline void Cmd_EndTokenizedString(CmdArgs *args)
{
	int n = args->nesting;
	if (n != -1) {
		args->totalUsedArgvPool -= args->argc[n];
		args->totalUsedArgvPool -= args->argshift[n];
		args->totalUsedTextPool -= args->usedTextPool[n];
		args->nesting = n - 1;
	}
}
