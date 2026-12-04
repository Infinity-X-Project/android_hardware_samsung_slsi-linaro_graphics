/* SPDX-License-Identifier: (GPL-2.0 WITH Linux-syscall-note) OR Apache-2.0 */
#ifndef _UAPI_PANFROST_MEMTRACK_QUERY_H
#define _UAPI_PANFROST_MEMTRACK_QUERY_H

#include <linux/types.h>
#include <linux/ioctl.h>

#define PFMT_VERSION 1U
#define PFMT_MAX_RECORDS 12U
#define PFMT_OTHER 0U
#define PFMT_GL 1U
#define PFMT_GRAPHICS 2U
#define PFMT_MULTIMEDIA 3U
#define PFMT_CAMERA 4U
#define PFMT_COMPLETE 1U
#define PFMT_UNACCOUNTED (1U << 2)
#define PFMT_SHARED_PSS (1U << 4)
#define PFMT_PRIVATE (1U << 5)
#define PFMT_SYSTEM (1U << 6)
#define PFMT_DEDICATED (1U << 7)
#define PFMT_NONSECURE (1U << 8)
#define PFMT_SECURE (1U << 9)

struct pfmt_record {
	__aligned_u64 bytes;
	__u32 flags;
	__u32 reserved;
};

/* Request: version, size, pid and type only; remaining bytes must be zero.
 * Response: same identity, fixed count, COMPLETE, exact record classes.
 * PID zero GL is a global total, not a sum of process residuals. No
 * user-supplied completeness assertion and no address/pointer in the ABI.
 */
struct pfmt_query {
	__u32 version;
	__u32 size;
	__u32 pid;
	__u32 type;
	__u32 count;
	__u32 status;
	__u32 reserved[2];
	struct pfmt_record records[PFMT_MAX_RECORDS];
};

/* Dedicated provider device, never a render-node ioctl. */
#define PFMT_QUERY _IOWR(0xb7, 0x20, struct pfmt_query)

#endif
