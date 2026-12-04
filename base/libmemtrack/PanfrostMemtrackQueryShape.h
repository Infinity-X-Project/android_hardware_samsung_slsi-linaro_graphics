/* SPDX-License-Identifier: (GPL-2.0-only OR Apache-2.0) */
#ifndef PANFROST_MEMTRACK_QUERY_SHAPE_H
#define PANFROST_MEMTRACK_QUERY_SHAPE_H

static inline unsigned int pfmt_count(unsigned int type)
{
	if (type > PFMT_CAMERA)
		return 0;
	return type == PFMT_GRAPHICS ? 4U : PFMT_MAX_RECORDS;
}

static inline unsigned int pfmt_flags(unsigned int type, unsigned int index)
{
	unsigned int flags = PFMT_UNACCOUNTED;

	flags |= index & 1U ? PFMT_DEDICATED : PFMT_SYSTEM;
	flags |= index & 2U ? PFMT_SECURE : PFMT_NONSECURE;
	if (type == PFMT_GRAPHICS || index / 4U == 1U)
		flags |= PFMT_SHARED_PSS;
	else if (index / 4U == 0U)
		flags |= PFMT_PRIVATE;
	return flags;
}

/* A global GL total has no process ownership split. Keep the fixed GL
 * record count for legacy HAL sizing, but only slots 8..11 may be nonzero.
 * The first two ownership classes are not additional global charges.
 */
static inline int pfmt_slot_permitted(unsigned int pid, unsigned int type,
				      unsigned int index)
{
	if (pid)
		return 1;
	return type == PFMT_GL && index >= 8U;
}

#endif
