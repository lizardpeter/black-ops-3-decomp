// The few GameChat2 flat C declarations the reconstruction uses (win32/win_voice.cpp).
//
// Build environment, not game source. The original includes the Microsoft GDK's GameChat2.h and calls the flat C
// exports of GameChat2.dll (16 imports; enhanced/offline/gamechat2_stub.cpp is the enhanced build's stand-in, with
// the signatures as the exe calls them). These are the SDK's declarations, trimmed; in the hybrid build each function
// resolves to the original's import address table entry.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef int HRESULT;

// game_chat_data_frame_transport_requirement
enum game_chat_data_frame_transport_requirement
{
	game_chat_data_frame_transport_requirement_guaranteed = 0,
	game_chat_data_frame_transport_requirement_best_effort = 1,
};

struct game_chat_data_frame
{
	unsigned int target_endpoint_identifier_count;
	const unsigned long long *target_endpoint_identifiers;
	game_chat_data_frame_transport_requirement transport_requirement;
	unsigned int packet_byte_count;
	const unsigned char *packet_buffer;
};
static_assert(sizeof(game_chat_data_frame) == 0x20, "game_chat_data_frame");

typedef const game_chat_data_frame *const *game_chat_data_frame_array;

HRESULT ChatManagerStartProcessingDataFrames(unsigned int *dataFrameCount, game_chat_data_frame_array *dataFrames);
HRESULT ChatManagerFinishProcessingDataFrames(game_chat_data_frame_array dataFrames);
// Reports the failed call and fails fast; the exe follows every call with an int3.
void GameChatFailFastWithInform(HRESULT hr, const wchar_t *function);

#ifdef __cplusplus
}
#endif
