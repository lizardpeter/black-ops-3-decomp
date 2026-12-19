// win32/win_voice_frames.h: what the exe inlines into sub_141EE98E0 (GameChat2's data frames), shared by the faithful
// copy (src/win32/win_voice.cpp) and the enhanced one (enhanced/win32/win_voice.cpp) so the two differ only where the
// enhanced build means them to.
#pragma once

#include <GameChat2.h>
#include <stdlib.h>
#include <string.h>
#include <vcruntime_statics.h>

#include "win32/win_voice.h"

// The CRT's inline memcpy_s (corecrt_memcpy_s.h), as inlined at 141EE9A4F with a destination that is never null.
static inline int Voice_InlineMemcpy_s(void *dst, unsigned long long dstSize, const void *src,
                                       unsigned long long count)
{
	if (!count)
		return 0;
	if (!src || dstSize < count)
	{
		memset(dst, 0, dstSize);
		if (!src)
		{
			*_errno() = 22;  // EINVAL
			_invalid_parameter_noinfo();
			return 22;
		}
		if (dstSize < count)
		{
			*_errno() = 34;  // ERANGE
			_invalid_parameter_noinfo();
			return 34;
		}
		return 22;
	}
	memcpy(dst, src, count);
	return 0;
}

// std::deque<T>::push_back (MSVC) with one element a block, inlined twice into sub_141EE98E0.
template <class T, class Growmap>
static inline void Voice_PushBack(VoiceDeque<T> *queue, const T *value, Growmap growmap)
{
	if (queue->mapSize <= queue->size + 1)
		growmap();
	queue->off &= queue->mapSize - 1;
	unsigned long long block = (queue->off + queue->size) & (queue->mapSize - 1);
	if (!queue->map[block])
		queue->map[block] = (T *)::operator new(sizeof(T));
	memcpy(queue->map[block], value, sizeof(T));
	++queue->size;
}

// GameChat2.h's chat_manager::singleton_instance(): a function-local static whose destructor (sub_142D9EA10) does
// nothing, so all that is left is the thread-safe static's guard.
static inline void Voice_ChatManagerInstance()
{
	if (s_chatManagerInstanceGuard > _Init_thread_epoch)
	{
		_Init_thread_header(&s_chatManagerInstanceGuard);
		if (s_chatManagerInstanceGuard == -1)
		{
			atexit(sub_142D9EA10);
			_Init_thread_footer(&s_chatManagerInstanceGuard);
		}
	}
}

// The packet the frame loop builds: one stack slot for both kinds (the exe uses RSP+0x50 for each).
union VoiceFramePacket
{
	VoiceEndpointPacket endpoint;
	VoiceSendPacket send;
};

// Queues a guaranteed frame's packet for each of its endpoints (141EE9A23-141EE9B92).
static inline void Voice_QueueGuaranteedFrame(const game_chat_data_frame *frame, VoiceFramePacket *packet)
{
	for (unsigned int target = 0; target < frame->target_endpoint_identifier_count; ++target)
	{
		int endpoint = (int)frame->target_endpoint_identifiers[target];
		unsigned int size = frame->packet_byte_count;
		if (size >= 0x100)
			continue;
		packet->endpoint.size = size;
		Voice_InlineMemcpy_s(packet->endpoint.data, sizeof(packet->endpoint.data), frame->packet_buffer, size);
		packet->endpoint.endpoint = endpoint;
		VoiceDeque<VoiceEndpointPacket> *queue = &s_voiceEndpoints[endpoint].queue;
		Voice_PushBack(queue, &packet->endpoint, [queue] { sub_141EEAE40(queue); });
	}
}

// Queues a best-effort (audio) frame's packet for everyone (141EE9BC0-141EE9CC8).
static inline void Voice_QueueAudioFrame(const game_chat_data_frame *frame, VoiceFramePacket *packet)
{
	packet->send.size = frame->packet_byte_count + 1;
	if (packet->send.size >= 0xFF)
		return;
	packet->send.data[0] = (unsigned char)packet->send.size;
	sub_141EE7F30(packet->send.data + 1, 0xFF, frame->packet_buffer, frame->packet_byte_count);
	Voice_PushBack(&s_voiceSendQueue, &packet->send, [] { sub_141EEAFE0(); });
}
