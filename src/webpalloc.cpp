// The C runtime calls of libwebp, on the heap of the current thread.
#include <e32std.h>

extern "C" {

void* malloc(unsigned int aSize)
	{
	return aSize > unsigned(KMaxTInt / 2) ? NULL : User::Alloc(aSize);
	}

void* calloc(unsigned int aCount, unsigned int aSize)
	{
	if (aSize != 0 && aCount > unsigned(KMaxTInt / 2) / aSize)
		return NULL;
	return User::AllocZ(aCount * aSize);
	}

void free(void* aPtr)
	{
	User::Free(aPtr);
	}

int memcmp(const void* aLeft, const void* aRight, unsigned int aSize)
	{
	const TUint8* left = static_cast<const TUint8*>(aLeft);
	const TUint8* right = static_cast<const TUint8*>(aRight);
	for (; aSize != 0; --aSize, ++left, ++right)
		{
		if (*left != *right)
			return *left - *right;
		}
	return 0;
	}

}

// Only the encoder side of utils.c calls this.
extern "C" int GetColorPalette(const struct WebPPicture*, unsigned int*)
	{
	return 0;
	}
