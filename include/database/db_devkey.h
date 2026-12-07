#pragma once
// The development fastfile key server (docs/network.md section 5, records/bugs.tsv B0005). Original names unknown.

// 0 idle, 1 request sent and waiting, 2 key received, 3 failed. DB_GetZoneKey (14149EAC0) sets 0, calls
// DB_PollDevKeyServer until the state is 2 or 3, and on 3 waits for the built-in key table instead.
extern int s_devKeyState;  // 14F3AE4B8

void DB_PollDevKeyServer();  // 14149E870
