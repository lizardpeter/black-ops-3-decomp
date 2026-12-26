// LUI/UI_DataModel.cpp, Microsoft Store.
#include <string.h>
#include "lui/ui_datamodel.h"
#include "universal/q_shared.h"

// 142135370
int UI_Model_GetInt(unsigned short nodeIndex)
{
	if (!nodeIndex || s_modelNodePool[nodeIndex].data.dataType != UI_MODEL_DT_INT)
		return 0;
	return s_modelNodePool[nodeIndex].data.integer;
}

// 1421353A0. Also inlined in the initial menu step of Com_Frame.
bool UI_Model_SetInt(unsigned short nodeIndex, int newValue)
{
	if (!nodeIndex)
		return false;
	UIModelData &data = s_modelNodePool[nodeIndex].data;
	if (data.dataType == UI_MODEL_DT_INT && data.integer == newValue)
		return false;
	data.dataType = UI_MODEL_DT_INT;
	data.integer = newValue;
	UI_Model_NotifySubscriptions(nodeIndex);
	return true;
}

// 1421353F0
bool UI_Model_SetReal(unsigned short nodeIndex, float newValue)
{
	if (!nodeIndex)
		return false;
	UIModelData &data = s_modelNodePool[nodeIndex].data;
	if (data.dataType == UI_MODEL_DT_REAL && data.real == newValue)
		return false;
	data.real = newValue;
	data.dataType = UI_MODEL_DT_REAL;
	UI_Model_NotifySubscriptions(nodeIndex);
	return true;
}

// Hunk_UserAlloc and Hunk_UserFree dispatch through the first word of the hunk.
struct UIModelStringHunk
{
	int allocator;
};

struct UIModelAllocator
{
	void *(*alloc)(UIModelStringHunk *, size_t, int, const char *);
	void (*free)(UIModelStringHunk *, const void *);
	void *other[3];
};

extern UIModelStringHunk *s_modelStringHunk;
extern UIModelAllocator s_modelAllocators[];

// 142135440
bool UI_Model_SetString(unsigned short nodeIndex, const char *newValue)
{
	if (!nodeIndex || !newValue)
		return false;
	UIModelData &data = s_modelNodePool[nodeIndex].data;
	if (data.dataType == UI_MODEL_DT_STRING && data.string)
	{
		if (!I_strncmp(data.string, newValue, 0x7FFFFFFF))
			return false;
		s_modelAllocators[s_modelStringHunk->allocator].free(s_modelStringHunk, data.string);
	}
	int size = 1;
	while (newValue[size - 1])
		++size;
	void *copy = s_modelAllocators[s_modelStringHunk->allocator].alloc(s_modelStringHunk, size, 8, "");
	memcpy(copy, newValue, size);
	data.dataType = UI_MODEL_DT_STRING;
	data.string = (const char *)copy;
	UI_Model_NotifySubscriptions(nodeIndex);
	return true;
}

// 142135580
bool UI_Model_SetBool(unsigned short nodeIndex, bool newValue)
{
	if (!nodeIndex)
		return false;
	UIModelData &data = s_modelNodePool[nodeIndex].data;
	if (data.dataType == UI_MODEL_DT_BOOL && data.boolean == newValue)
		return false;
	data.dataType = UI_MODEL_DT_BOOL;
	data.boolean = newValue;
	UI_Model_NotifySubscriptions(nodeIndex);
	return true;
}
