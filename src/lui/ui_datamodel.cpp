// LUI/UI_DataModel.cpp, Microsoft Store.
#include <string.h>
#include "lui/ui_datamodel.h"
#include "universal/com_table_hash.h"
#include "universal/dvar.h"
#include "universal/sys_critsect.h"
#include "qcommon/qcommon.h"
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

struct UIModelSubscriptionEntry
{
	void *luaVM;
	int luaFuncRef;
	unsigned short model;
	unsigned short next;
};
static_assert(sizeof(UIModelSubscriptionEntry) == 16, "UIModelSubscriptionEntry");

extern unsigned short s_firstFreeModelNode;
extern unsigned short s_firstFreeSubscription;
extern UIModelSubscriptionEntry s_subscriptionPool[10000];
extern const dvar_t *unk_1490FC520;
void Sys_Error(const char *format, ...);

// 142134700
unsigned short UI_Model_AllocateNode(unsigned short parent, const char *key, bool persistent)
{
	if (!key)
		return 0;
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_LUI, SCOPED_CRITSECT_NORMAL);
	unsigned short index = s_firstFreeModelNode;
	int length = 0;
	while (key[length])
		++length;
	if (index && length < 64)
	{
		UIModelNode &node = s_modelNodePool[index];
		s_firstFreeModelNode = node.nextSibling;
		node.ancestor = parent;
		node.nextSibling = 0;
		node.keyHash = CellHash(key);
		node.persistent = persistent;
		if (parent)
		{
			node.nextSibling = s_modelNodePool[parent].firstChild;
			s_modelNodePool[parent].firstChild = index;
		}
	}
	else
	{
		index = 0;
		if (Dvar_GetInt(unk_1490FC520) == 1)
			Com_Error_("", 0, ERR_DROP, "EXE_LUI_OUT_OF_MEMORY");
		else if (Dvar_GetInt(unk_1490FC520) == 2)
			Sys_Error("EXE_LUI_OUT_OF_MEMORY");
	}
	ScopedCriticalSection_Destruct(&lock);
	return index;
}

// 1421348E0. The third argument permits creation. Only new nodes receive
// the fourth argument's persistence flag.
unsigned short UI_Model_GetModelFromPath(unsigned short parent, const char *path, bool createIfMissing, bool persistent)
{
	while (parent)
	{
		char key[64];
		int length = 0;
		while (*path && *path != '.')
		{
			if (length == 63)
				__builtin_trap();
			key[length++] = *path++;
		}
		key[length] = 0;
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_LUI, SCOPED_CRITSECT_NORMAL);
		unsigned int hash = CellHash(key);
		unsigned short node = s_modelNodePool[parent].firstChild;
		int visited = 0;
		while (node)
		{
			if (visited++ == 0x9000)
			{
				node = 0;
				break;
			}
			if (s_modelNodePool[node].keyHash == hash)
				break;
			node = s_modelNodePool[node].nextSibling;
		}
		ScopedCriticalSection_Destruct(&lock);
		if (!node && createIfMissing)
			node = UI_Model_AllocateNode(parent, key, persistent);
		if (!*path)
			return node;
		parent = node;
		++path;
	}
	return 0;
}

// 142134D10. Store resets the subscriptions without releasing model nodes.
void sub_142134D10()
{
	for (int i = 0; i < 10000; ++i)
	{
		UIModelSubscriptionEntry &entry = s_subscriptionPool[i];
		entry.luaFuncRef = -2;
		entry.next = (unsigned short)(i + 1);
		entry.luaVM = nullptr;
		entry.model = 0;
	}
	for (int i = 0; i < 0x9000; ++i)
		s_modelNodePool[i].firstSubscription = 0;
	s_subscriptionPool[9999].next = 0;
	s_firstFreeSubscription = 1;
}

// 1421355D0. Unlink a subscription without recycling its Lua reference.
void sub_1421355D0(unsigned short subscription)
{
	if (!subscription)
		return;
	UIModelSubscriptionEntry &entry = s_subscriptionPool[subscription];
	if (!entry.model)
		return;
	unsigned short *link = &s_modelNodePool[entry.model].firstSubscription;
	while (*link && *link != subscription)
		link = &s_subscriptionPool[*link].next;
	if (*link)
		*link = entry.next;
	entry.model = 0;
	entry.next = 0;
}
