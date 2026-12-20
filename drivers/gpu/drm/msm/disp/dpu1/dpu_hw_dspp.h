/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (c) 2015-2018, The Linux Foundation. All rights reserved.
 */

#ifndef _DPU_HW_DSPP_H
#define _DPU_HW_DSPP_H

struct dpu_hw_dspp;

/**
 * struct dpu_hw_pcc_coeff - PCC coefficient structure for one output component
 * @c: constant coefficient.
 * @r: red linear coefficient.
 * @g: green linear coefficient.
 * @b: blue linear coefficient.
 * @rg: red*green cross coefficient.
 * @rb: red*blue cross coefficient.
 * @gb: green*blue cross coefficient.
 * @rgb: red*green*blue cross coefficient.
 * @rr: red*red second order coefficient.
 * @gg: green*green second order coefficient.
 * @bb: blue*blue second order coefficient.
 *
 * The v4 register layout (11 groups of three 32 bit lanes, offsets 0x04
 * through 0x84) is verified from the vendor v4 writer.  The kernel only uses
 * the linear terms (S3.15 encoding, described in dpu_crtc.c); the remaining
 * fields are written as zero so a previous commit cannot leave stale
 * constant, cross or second order terms behind.  The bit width, signedness
 * and fixed-point scaling of those non-linear terms remain unverified.
 */

struct dpu_hw_pcc_coeff {
	__u32 c;
	__u32 r;
	__u32 g;
	__u32 b;
	__u32 rg;
	__u32 rb;
	__u32 gb;
	__u32 rgb;
	__u32 rr;
	__u32 gg;
	__u32 bb;
};

/**
 * struct dpu_hw_pcc - pcc feature structure
 * @r: red coefficients.
 * @g: green coefficients.
 * @b: blue coefficients.
 */
struct dpu_hw_pcc_cfg {
	struct dpu_hw_pcc_coeff r;
	struct dpu_hw_pcc_coeff g;
	struct dpu_hw_pcc_coeff b;
};

#define DPU_IGC_LUT_SIZE 256

/**
 * struct dpu_hw_igc_lut - IGC (inverse gamma) LUT, 12-bit values
 * @c0: color0 component lut
 * @c1: color1 component lut
 * @c2: color2 component lut
 *
 * The table data ports are shared in DSPP Top.  Each DSPP has its own
 * IGC enable register, so the data ports are serialised across commits.
 */
struct dpu_hw_igc_lut {
	__u32 c0[DPU_IGC_LUT_SIZE];
	__u32 c1[DPU_IGC_LUT_SIZE];
	__u32 c2[DPU_IGC_LUT_SIZE];
};

#define DPU_GAMUT_LUT_SIZE	0x9a70

/**
 * struct dpu_hw_gamut_lut - packed 3D gamut payload
 * @data: 0x9a70-byte blob: flags/mode/1D tables/4 interleaved banks
 * @len: blob length, must be DPU_GAMUT_LUT_SIZE
 *
 * The layout is the vendor SDM 0x9a70 payload; userspace builds it from
 * the panel's QDCM FT3 table.  The kernel validates the size and mode.
 */
struct dpu_hw_gamut_lut {
	const void *data;
	__u32 len;
};

/**
 * struct dpu_hw_dspp_ops - interface to the dspp hardware driver functions
 * Caller must call the init function to get the dspp context for each dspp
 * Assumption is these functions will be called after clocks are enabled
 */
struct dpu_hw_dspp_ops {
	/**
	 * setup_pcc - setup dspp pcc
	 * @ctx: Pointer to dspp context
	 * @cfg: Pointer to configuration
	 */
	void (*setup_pcc)(struct dpu_hw_dspp *ctx, struct dpu_hw_pcc_cfg *cfg);

	/**
	 * setup_igc - setup dspp igc
	 * @ctx: Pointer to dspp context
	 * @igc_lut: Pointer to lut content, NULL disables the block
	 */
	void (*setup_igc)(struct dpu_hw_dspp *ctx,
			  struct dpu_hw_igc_lut *igc_lut);

	/**
	 * setup_gamut - setup the 3D gamut block
	 * @ctx: Pointer to dspp context
	 * @gamut_lut: packed vendor payload or NULL to disable
	 */
	void (*setup_gamut)(struct dpu_hw_dspp *ctx,
			    const struct dpu_hw_gamut_lut *gamut_lut);

};

/**
 * struct dpu_hw_dspp - dspp description
 * @base: Hardware block base structure
 * @hw: Block hardware details
 * @hw_top: Shared IGC LUT data ports (DSPP Top block)
 * @idx: DSPP index
 * @cap: Pointer to layer_cfg
 * @ops: Pointer to operations possible for this DSPP
 */
struct dpu_hw_dspp {
	struct dpu_hw_blk base;
	struct dpu_hw_blk_reg_map hw;
	struct dpu_hw_blk_reg_map hw_top;

	/* dspp */
	int idx;
	const struct dpu_dspp_cfg *cap;

	/* Ops */
	struct dpu_hw_dspp_ops ops;
};

/**
 * dpu_hw_dspp - convert base object dpu_hw_base to container
 * @hw: Pointer to base hardware block
 * return: Pointer to hardware block container
 */
static inline struct dpu_hw_dspp *to_dpu_hw_dspp(struct dpu_hw_blk *hw)
{
	return container_of(hw, struct dpu_hw_dspp, base);
}

struct dpu_hw_dspp *dpu_hw_dspp_init(struct drm_device *dev,
				     const struct dpu_dspp_cfg *cfg,
				     void __iomem *addr);

#endif /*_DPU_HW_DSPP_H */

