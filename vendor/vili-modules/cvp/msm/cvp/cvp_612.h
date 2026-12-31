/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * What the lahaina msm_cvp needs on 6.12 that 5.4 had elsewhere. The EVA
 * firmware boots with the MDT loader and PAS (the driver's own
 * CVP_MDT_ENABLED path) instead of PIL, and buffers come from the qcom
 * DMA-BUF heaps.
 */
#ifndef CVP_612_H
#define CVP_612_H

#include <linux/compat.h>
#include <linux/device.h>
#include <linux/dma-buf.h>
#include <linux/vmalloc.h>
#include <linux/firmware/qcom/qcom_scm.h>
#include <linux/qcom-dma-mapping.h>
#include <linux/qcom_dma_heap.h>
#include <soc/qcom/of_common.h>

#define CVP_MDT_ENABLED 1

/* this module is the provider: take the real prototypes of msm_cvp_vidc.h */
#ifndef CONFIG_MSM_CVP
#define CONFIG_MSM_CVP 1
#endif

/* the names ION gave the flags the qcom heaps still use */
#define ION_FLAG_CACHED		QCOM_DMA_HEAP_FLAG_CACHED
#define ION_FLAG_SECURE		QCOM_DMA_HEAP_FLAG_SECURE
#define ION_FLAG_CP_PIXEL	QCOM_DMA_HEAP_FLAG_CP_PIXEL
#define ION_FLAG_CP_NON_PIXEL	QCOM_DMA_HEAP_FLAG_CP_NON_PIXEL
#define ION_FLAG_CP_CAMERA	QCOM_DMA_HEAP_FLAG_CP_CAMERA

static inline int hyp_assign_phys(phys_addr_t addr, u64 size, int *src_vms,
				  int src_n, int *dst_vms, int *dst_perms, int dst_n)
{
	struct qcom_scm_vmperm newvm[4];
	u64 srcvm = 0;
	int i;

	if (dst_n > ARRAY_SIZE(newvm))
		return -EINVAL;
	for (i = 0; i < src_n; i++)
		srcvm |= BIT_ULL(src_vms[i]);
	for (i = 0; i < dst_n; i++) {
		newvm[i].vmid = dst_vms[i];
		newvm[i].perm = dst_perms[i];
	}
	return qcom_scm_assign_mem(addr, size, &srcvm, newvm, dst_n);
}

#ifndef DMA_ATTR_IOMMU_USE_UPSTREAM_HINT
#define DMA_ATTR_IOMMU_USE_UPSTREAM_HINT 0
#endif

#endif
