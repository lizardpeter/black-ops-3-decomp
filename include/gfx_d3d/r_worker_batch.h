// Input storage shared by the water, drawing and effect worker callbacks.
#pragma once

extern char unk_143112F50[];
void jqFreeBatchData(void *queue, void *input);

namespace worker_batch
{
// Small jobs store the command directly in the batch. The size is read again after executing it.
inline bool ExternalInput(const char *batch)
{
	return *(const unsigned int *)(*(const char *const *)(batch + 0x18) + 8) > 0xD0;
}

inline char *Command(char *batch)
{
	return ExternalInput(batch) ? *(char **)batch : batch + 0x24;
}

inline void Finish(char *batch)
{
	if (ExternalInput(batch))
		jqFreeBatchData(unk_143112F50, *(void **)batch);
}
}
