// LUI/UI_DataModel.cpp, Microsoft Store.
#include <string.h>
#include "lui/ui_datamodel.h"
#include "lui/lui_cod.h"
#include "_external/hks/hks.h"
#include "universal/sys_thread.h"
#include "universal/com_table_hash.h"
#include "universal/dvar.h"
#include "universal/sys_critsect.h"
#include "qcommon/qcommon.h"
#include "universal/q_shared.h"
#include "universal/q_string.h"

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
	lua_State *luaVM;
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

// 142134FE0. Unlink every listener before releasing the subtree.
void UI_Model_UnsubscribeAndFreeModel(unsigned short index)
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_LUI, SCOPED_CRITSECT_NORMAL);
	UIModelNode &node = s_modelNodePool[index];
	unsigned short subscription = node.firstSubscription;
	while (subscription)
	{
		unsigned short next = s_subscriptionPool[subscription].next;
		sub_1421355D0(subscription);
		subscription = next;
	}
	unsigned short child = node.firstChild;
	while (child)
	{
		unsigned short next = s_modelNodePool[child].nextSibling;
		UI_Model_UnsubscribeAndFreeModel(child);
		child = next;
	}
	UI_Model_FreeModel(index);
	ScopedCriticalSection_Destruct(&lock);
}

long long sub_141E19DE0(lua_State *vm, int table, int key);
void sub_141E19EB0(lua_State *vm, int table, int key, long long value);

// 142135100. A remaining subscription keeps this node alive.
void UI_Model_FreeModel(unsigned short index)
{
	if (!index)
		return;
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_LUI, SCOPED_CRITSECT_NORMAL);
	UIModelNode &node = s_modelNodePool[index];
	if (!node.firstSubscription)
	{
		unsigned short child = node.firstChild;
		while (child)
		{
			unsigned short next = s_modelNodePool[child].nextSibling;
			if (child != index)
				UI_Model_FreeModel(child);
			child = next;
		}
		if (node.data.dataType == UI_MODEL_DT_STRING)
		{
			s_modelAllocators[s_modelStringHunk->allocator].free(s_modelStringHunk, node.data.string);
			node.data.string = nullptr;
		}
		if (node.data.dataType == UI_MODEL_DT_FUNCTION)
		{
			int ref = node.data.integer;
			if (ref >= 0)
			{
				lua_State *vm = UI_luaVM;
				long long head = sub_141E19DE0(vm, -10000, 2);
				sub_141E19EB0(vm, -10000, ref, head);
				sub_141E19EB0(vm, -10000, 2, ref - 1);
			}
			node.data.integer = -2;
		}
		if (node.ancestor)
		{
			unsigned short *link = &s_modelNodePool[node.ancestor].firstChild;
			while (*link && *link != index)
				link = &s_modelNodePool[*link].nextSibling;
			if (*link)
				*link = node.nextSibling;
		}
		memset(&node, 0, sizeof(node));
		node.index = index;
		node.nextSibling = s_firstFreeModelNode;
		s_firstFreeModelNode = index;
	}
	ScopedCriticalSection_Destruct(&lock);
}

extern int dword_1486F0D98;
extern int s_uiWeakTableRef;
extern const dvar_t *unk_148DEE408;
void lua_rawgeti(lua_State *vm, int table, int key);
void lua_remove(lua_State *vm, int index);
void Lua_CoD_LuaStateManager_Error(const char *message, lua_State *vm);

// 142134AF0. Take the next link before handing control to the Lua callback.
void UI_Model_NotifySubscriptions(unsigned short modelIndex)
{
	if (!modelIndex)
		return;
	unsigned short subscription = s_modelNodePool[modelIndex].firstSubscription;
	if (!subscription)
		return;

	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_LUI, SCOPED_CRITSECT_NORMAL);
	if (Sys_IsMainThread())
		++dword_1486F0D98;
	do
	{
		const UIModelSubscriptionEntry &entry = s_subscriptionPool[subscription];
		if (entry.model != modelIndex)
			break;
		lua_State *vm = entry.luaVM;
		lua_rawgeti(vm, -10000, s_uiWeakTableRef);
		lua_rawgeti(vm, -1, entry.luaFuncRef);
		lua_remove(vm, -2);
		vm->top->v.ptr = (void *)(unsigned long long)modelIndex;
		vm->top->t = 2;  // light userdata
		++vm->top;
		subscription = entry.next;
		if (hksi_lua_pcall(vm, 1, 0, 0) && !Dvar_GetBool(unk_148DEE408))
			Lua_CoD_LuaStateManager_Error("Failed to notify model subscription", vm);
	} while (subscription);
	if (Sys_IsMainThread())
		--dword_1486F0D98;
	ScopedCriticalSection_Destruct(&lock);
}

extern unsigned short s_controllerModels[];
extern unsigned short s_messageDialogModel;
extern unsigned short s_messageDialogFields[6];
extern const char *const s_messageDialogKeys[6];
extern char s_modelStringBuffer[0xC0000];
extern UIModelStringHunk *(*unk_14310FF38)(void *, int, int, int, int, const char *, int);

// 142134D80. The Store build also creates the persistent message dialog.
void UI_Model_Init()
{
	s_modelStringHunk = unk_14310FF38(s_modelStringBuffer, sizeof(s_modelStringBuffer), 5, 2, 0, "UIModelAllocator", 0);
	for (unsigned short i = 0; i < 0x9000; ++i)
	{
		UIModelNode &node = s_modelNodePool[i];
		memset(&node, 0, sizeof(node));
		node.index = i;
		node.nextSibling = i + 1;
	}
	s_modelNodePool[0x8FFF].nextSibling = 0;
	s_firstFreeModelNode = 1;
	sub_142134D10();

	s_globalModel = UI_Model_AllocateNode(0, "global", true);
	for (int i = 0; i < 2; ++i)
	{
		char key[64];
		Com_sprintf(key, sizeof(key), "controller%d", i);
		s_controllerModels[i] = UI_Model_AllocateNode(s_globalModel, key, true);
	}

	if (!UI_Model_GetModelFromPath(s_globalModel, "messageDialog", false, false))
	{
		s_messageDialogModel = UI_Model_GetModelFromPath(s_globalModel, "messageDialog", true, true);
		for (int i = 0; i < 6; ++i)
			s_messageDialogFields[i] = UI_Model_GetModelFromPath(s_messageDialogModel, s_messageDialogKeys[i], true, true);
		UI_Model_SetInt(s_messageDialogFields[2], 0);
	}
}
