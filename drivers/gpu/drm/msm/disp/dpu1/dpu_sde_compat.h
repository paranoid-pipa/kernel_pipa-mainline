/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __DPU_SDE_COMPAT_H__
#define __DPU_SDE_COMPAT_H__

#include <drm/drm_crtc.h>
#include <drm/drm_device.h>
#include <drm/drm_plane.h>

#ifdef CONFIG_DRM_MSM_DISPLAY_ONLY

int dpu_sde_compat_init(struct drm_device *dev);
int dpu_sde_compat_plane_set_property(struct drm_plane *plane,
				      struct drm_plane_state *state,
				      struct drm_property *property,
				      uint64_t val);
int dpu_sde_compat_plane_get_property(struct drm_plane *plane,
				      const struct drm_plane_state *state,
				      struct drm_property *property,
				      uint64_t *val);
int dpu_sde_compat_crtc_set_property(struct drm_crtc *crtc,
				     struct drm_crtc_state *state,
				     struct drm_property *property,
				     uint64_t val);
int dpu_sde_compat_crtc_get_property(struct drm_crtc *crtc,
				     const struct drm_crtc_state *state,
				     struct drm_property *property,
				     uint64_t *val);

#else

static inline int dpu_sde_compat_init(struct drm_device *dev)
{
	return 0;
}

#endif /* CONFIG_DRM_MSM_DISPLAY_ONLY */
#endif /* __DPU_SDE_COMPAT_H__ */
