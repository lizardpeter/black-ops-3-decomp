// gfx_vk/vk_lock.h: a lock for the few instructions, or the one driver call, two threads can't make at once.
#pragma once

struct GfxVkLock
{
	volatile char held;
};

inline void Lock(GfxVkLock *lock)
{
	while (__atomic_test_and_set(&lock->held, __ATOMIC_ACQUIRE))
		;
}

inline void Unlock(GfxVkLock *lock)
{
	__atomic_clear(&lock->held, __ATOMIC_RELEASE);
}

struct HeldLock
{
	GfxVkLock *lock;

	explicit HeldLock(GfxVkLock *l) : lock(l) { Lock(l); }
	~HeldLock() { Unlock(lock); }
};
