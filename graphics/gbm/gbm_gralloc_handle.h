
#pragma once

#include <cros_gralloc/cros_gralloc_handle.h>

#define CROS_GRALLOC_HANDLE_MAGIC 0x60585351
#define CROS_GRALLOC_HANDLE_NUM_FDS 1

static inline struct cros_gralloc_handle *cros_gralloc_handle(buffer_handle_t handle)
{
	return (struct cros_gralloc_handle *)handle;
}
