// SPDX-License-Identifier: GPL-2.0-only
/*
 * Minimal Qualcomm SDE DRM property compatibility layer for running
 * untouched vendor libsdedrm.so / composer-service on upstream DPU1
 * (CONFIG_DRM_MSM_DISPLAY_ONLY).
 *
 * Exposes read-only capabilities/mode_properties blobs derived from the
 * real DPU1 catalog and accepts SDE-specific atomic properties so
 * SurfaceFlinger can compose via AdrenoGLES/KGSL and present frames on
 * /dev/dri/card0.
 */

#include <linux/dma-fence.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/sync_file.h>
#include <drm/drm_blend.h>
#include <drm/drm_connector.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_modes.h>
#include <drm/drm_property.h>
#include <drm/drm_plane.h>
#include <drm/drm_crtc.h>
#include <drm/drm_print.h>

#include "msm_drv.h"
#include "dpu_kms.h"
#include "dpu_hw_catalog.h"
#include "dpu_sde_compat.h"

#define SDE_COMPAT_MAX_PROPS 32
#define SDE_COMPAT_BLOB_SIZE 4096

struct dpu_sde_prop_store {
	struct drm_property *props[SDE_COMPAT_MAX_PROPS];
	unsigned int count;
};

static struct dpu_sde_prop_store plane_store;
static struct dpu_sde_prop_store crtc_store;
static struct dpu_sde_prop_store conn_store;

static bool store_has_prop(const struct dpu_sde_prop_store *s,
			   const struct drm_property *prop)
{
	unsigned int i;

	for (i = 0; i < s->count; i++) {
		if (s->props[i] == prop)
			return true;
	}
	return false;
}

static void store_add_prop(struct dpu_sde_prop_store *s,
			   struct drm_property *prop)
{
	if (!prop || store_has_prop(s, prop))
		return;
	if (s->count < SDE_COMPAT_MAX_PROPS)
		s->props[s->count++] = prop;
}

static struct drm_property *find_obj_prop(struct drm_mode_object *obj,
					  const char *name)
{
	int i;

	if (!obj || !obj->properties)
		return NULL;
	for (i = 0; i < obj->properties->count; i++) {
		struct drm_property *p = obj->properties->properties[i];

		if (p && !strcmp(p->name, name))
			return p;
	}
	return NULL;
}

static struct drm_property *get_or_create_range(struct drm_device *dev,
						struct drm_mode_object *obj,
						struct dpu_sde_prop_store *s,
						const char *name,
						u64 min, u64 max, u64 def)
{
	struct drm_property *prop = find_obj_prop(obj, name);
	unsigned int i;

	if (prop)
		return prop;

	if (s) {
		for (i = 0; i < s->count; i++) {
			if (!strcmp(s->props[i]->name, name)) {
				drm_object_attach_property(obj, s->props[i], def);
				return s->props[i];
			}
		}
	}

	prop = drm_property_create_range(dev, 0, name, min, max);
	if (!prop)
		return NULL;
	drm_object_attach_property(obj, prop, def);
	if (s)
		store_add_prop(s, prop);
	return prop;
}

static struct drm_property *get_or_create_enum(struct drm_device *dev,
					       struct drm_mode_object *obj,
					       struct dpu_sde_prop_store *s,
					       const char *name,
					       const struct drm_prop_enum_list *list,
					       int num_values, u64 def)
{
	struct drm_property *prop = find_obj_prop(obj, name);
	unsigned int i;

	if (prop)
		return prop;

	if (s) {
		for (i = 0; i < s->count; i++) {
			if (!strcmp(s->props[i]->name, name)) {
				drm_object_attach_property(obj, s->props[i], def);
				return s->props[i];
			}
		}
	}

	prop = drm_property_create_enum(dev, 0, name, list, num_values);
	if (!prop)
		return NULL;
	drm_object_attach_property(obj, prop, def);
	if (s)
		store_add_prop(s, prop);
	return prop;
}

static int attach_immutable_blob(struct drm_device *dev,
				 struct drm_mode_object *obj,
				 const char *name,
				 const char *data, size_t len)
{
	struct drm_property *prop;
	struct drm_property_blob *blob;

	if (find_obj_prop(obj, name))
		return 0;

	prop = drm_property_create(dev, DRM_MODE_PROP_BLOB | DRM_MODE_PROP_IMMUTABLE,
				   name, 0);
	if (!prop)
		return -ENOMEM;

	blob = drm_property_create_blob(dev, len, data);
	if (IS_ERR(blob)) {
		drm_property_destroy(dev, prop);
		return PTR_ERR(blob);
	}

	drm_object_attach_property(obj, prop, blob->base.id);
	return 0;
}

static int init_plane_sde_props(struct drm_device *dev,
				struct dpu_kms *dpu_kms,
				struct drm_plane *plane)
{
	static const struct drm_prop_enum_list e_blend_op[] = {
		{ 0, "none" },
		{ 1, "premulti" },
		{ 2, "coverage" },
	};
	static const struct drm_prop_enum_list e_src_config[] = {
		{ 0, "default" },
		{ 1, "deinterlace" },
	};
	static const struct drm_prop_enum_list e_fb_translation[] = {
		{ 0, "non_sec" },
		{ 1, "sec" },
		{ 2, "non_sec_direct_translation" },
		{ 3, "sec_direct_translation" },
	};
	static const struct drm_prop_enum_list e_multirect[] = {
		{ 0, "none" },
		{ 1, "parallel" },
		{ 2, "serial" },
	};
	const struct dpu_mdss_cfg *cat = dpu_kms->catalog;
	const struct dpu_sspp_cfg *sspp = cat->sspp_count ? &cat->sspp[0] : NULL;
	u32 max_lw = cat->caps && cat->caps->max_linewidth ? cat->caps->max_linewidth : 2560;
	u32 max_up = 20;
	u32 max_dn = 4;
	u64 max_bw = sspp && sspp->sblk && sspp->sblk->max_per_pipe_bw ?
		     sspp->sblk->max_per_pipe_bw * 1000ULL : 12000000000ULL;
	char *buf;
	int len = 0;
	unsigned int i;
	int ret;

	buf = kzalloc(SDE_COMPAT_BLOB_SIZE, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;

	get_or_create_range(dev, &plane->base, &plane_store,
			    "input_fence", 0, 65535, 0);
	get_or_create_enum(dev, &plane->base, &plane_store,
			   "blend_op", e_blend_op, ARRAY_SIZE(e_blend_op), 1);
	get_or_create_enum(dev, &plane->base, &plane_store,
			   "src_config", e_src_config, ARRAY_SIZE(e_src_config), 0);
	get_or_create_enum(dev, &plane->base, &plane_store,
			   "fb_translation_mode", e_fb_translation,
			   ARRAY_SIZE(e_fb_translation), 0);
	get_or_create_enum(dev, &plane->base, &plane_store,
			   "multirect_mode", e_multirect,
			   ARRAY_SIZE(e_multirect), 0);
	get_or_create_range(dev, &plane->base, &plane_store,
			    "color_fill", 0, U32_MAX, 0);
	get_or_create_range(dev, &plane->base, &plane_store,
			    "prefill_size", 0, U32_MAX, 0);
	get_or_create_range(dev, &plane->base, &plane_store,
			    "prefill_time", 0, U32_MAX, 0);

	len += scnprintf(buf + len, SDE_COMPAT_BLOB_SIZE - len, "pixel_formats=");
	for (i = 0; i < plane->format_count && len < SDE_COMPAT_BLOB_SIZE - 32; i++) {
		u32 f = plane->format_types[i];

		len += scnprintf(buf + len, SDE_COMPAT_BLOB_SIZE - len,
				 "%s%c%c%c%c", i ? " " : "",
				 f & 0xff, (f >> 8) & 0xff,
				 (f >> 16) & 0xff, (f >> 24) & 0xff);
		if (plane->funcs && plane->funcs->format_mod_supported &&
		    plane->funcs->format_mod_supported(plane, f,
						       DRM_FORMAT_MOD_QCOM_COMPRESSED) &&
		    len < SDE_COMPAT_BLOB_SIZE - 32) {
			u64 mod = DRM_FORMAT_MOD_QCOM_COMPRESSED;

			len += scnprintf(buf + len, SDE_COMPAT_BLOB_SIZE - len,
					 " %c%c%c%c/%llX/%llX",
					 f & 0xff, (f >> 8) & 0xff,
					 (f >> 16) & 0xff, (f >> 24) & 0xff,
					 (mod >> 56) & 0xffULL,
					 mod & ((1ULL << 56) - 1));
		}
	}
	len += scnprintf(buf + len, SDE_COMPAT_BLOB_SIZE - len,
			 "\nmax_linewidth=%u\n"
			 "max_upscale=%u\n"
			 "max_downscale=%u\n"
			 "max_horizontal_deci=0\n"
			 "max_vertical_deci=0\n"
			 "max_per_pipe_bw=%llu\n"
			 "max_per_pipe_bw_high=%llu\n",
			 max_lw, max_up, max_dn, max_bw, max_bw);

	ret = attach_immutable_blob(dev, &plane->base, "capabilities", buf, len + 1);
	kfree(buf);
	return ret;
}

static int init_crtc_sde_props(struct drm_device *dev,
			       struct dpu_kms *dpu_kms,
			       struct drm_crtc *crtc)
{
	static const struct drm_prop_enum_list e_sec_level[] = {
		{ 0, "non_sec" },
		{ 1, "sec" },
		{ 2, "sec_non_sec" },
	};
	const struct dpu_mdss_cfg *cat = dpu_kms->catalog;
	u32 max_lw = cat->caps && cat->caps->max_mixer_width ? cat->caps->max_mixer_width : 2560;
	u32 max_blend = cat->mixer_count && cat->mixer[0].sblk ?
			cat->mixer[0].sblk->maxblendstages : 11;
	u64 max_bw_lo = cat->perf ? cat->perf->max_bw_low * 1000ULL : 6800000000ULL;
	u64 max_bw_hi = cat->perf ? cat->perf->max_bw_high * 1000ULL : 24000000000ULL;
	u64 max_clk = dpu_kms->perf.max_core_clk_rate ? : 460000000ULL;
	char *buf;
	int len = 0;
	int ret;

	buf = kzalloc(SDE_COMPAT_BLOB_SIZE, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;

	get_or_create_range(dev, &crtc->base, &crtc_store,
			    "input_fence_timeout", 0, 10000, 2000);
	get_or_create_range(dev, &crtc->base, &crtc_store,
			    "output_fence", 0, U64_MAX, 0);
	get_or_create_range(dev, &crtc->base, &crtc_store,
			    "output_fence_offset", 0, 1, 0);
	get_or_create_range(dev, &crtc->base, &crtc_store,
			    "core_clk", 0, U64_MAX, max_clk);
	get_or_create_range(dev, &crtc->base, &crtc_store,
			    "core_ab", 0, U64_MAX, max_bw_hi);
	get_or_create_range(dev, &crtc->base, &crtc_store,
			    "core_ib", 0, U64_MAX, max_bw_hi);
	get_or_create_range(dev, &crtc->base, &crtc_store,
			    "llcc_ab", 0, U64_MAX, max_bw_hi);
	get_or_create_range(dev, &crtc->base, &crtc_store,
			    "llcc_ib", 0, U64_MAX, max_bw_hi);
	get_or_create_range(dev, &crtc->base, &crtc_store,
			    "dram_ab", 0, U64_MAX, max_bw_hi);
	get_or_create_range(dev, &crtc->base, &crtc_store,
			    "dram_ib", 0, U64_MAX, max_bw_hi);
	get_or_create_range(dev, &crtc->base, &crtc_store,
			    "rot_prefill_bw", 0, U64_MAX, max_bw_hi);
	get_or_create_range(dev, &crtc->base, &crtc_store,
			    "rot_clk", 0, U64_MAX, max_clk);
	get_or_create_range(dev, &crtc->base, &crtc_store,
			    "idle_time", 0, U64_MAX, 0);
	get_or_create_range(dev, &crtc->base, &crtc_store,
			    "sde_drm_roi_v1", 0, U64_MAX, 0);
	get_or_create_enum(dev, &crtc->base, &crtc_store,
			   "security_level", e_sec_level,
			   ARRAY_SIZE(e_sec_level), 0);

	len += scnprintf(buf + len, SDE_COMPAT_BLOB_SIZE - len,
			 "hw_version=%u\n"
			 "max_linewidth=%u\n"
			 "max_blendstages=%u\n"
			 "qseed_type=qseed3lite\n"
			 "has_src_split=1\n"
			 "max_bandwidth_low=%llu\n"
			 "max_bandwidth_high=%llu\n"
			 "max_mdp_clk=%llu\n"
			 "UBWC version=4\n"
			 "UBWC macrotile_mode=1\n"
			 "UBWC highest banking bit=16\n"
			 "UBWC swizzle=6\n"
			 "smart_dma_rev=smart_dma_v2p5\n"
			 "DDR version=DDR5\n",
			 cat->mdss_ver ? cat->mdss_ver->core_major_ver << 28 |
					 cat->mdss_ver->core_minor_ver << 16 : 0x60000000,
			 max_lw, max_blend, max_bw_lo, max_bw_hi, max_clk);

	ret = attach_immutable_blob(dev, &crtc->base, "capabilities", buf, len + 1);
	kfree(buf);
	return ret;
}

static int dpu_sde_compat_conn_set_property(struct drm_connector *conn,
					    struct drm_connector_state *state,
					    struct drm_property *property,
					    uint64_t val)
{
	if (store_has_prop(&conn_store, property))
		return 0;
	return -EINVAL;
}

static int dpu_sde_compat_conn_get_property(struct drm_connector *conn,
					    const struct drm_connector_state *state,
					    struct drm_property *property,
					    uint64_t *val)
{
	if (store_has_prop(&conn_store, property)) {
		*val = 0;
		return 0;
	}
	return -EINVAL;
}

static int hook_conn_funcs(struct drm_device *dev, struct drm_connector *conn)
{
	struct drm_connector_funcs *funcs;

	if (!conn->funcs)
		return 0;
	if (conn->funcs->atomic_set_property == dpu_sde_compat_conn_set_property &&
	    conn->funcs->atomic_get_property == dpu_sde_compat_conn_get_property)
		return 0;

	funcs = devm_kmemdup(dev->dev, conn->funcs, sizeof(*funcs), GFP_KERNEL);
	if (!funcs)
		return -ENOMEM;

	funcs->atomic_set_property = dpu_sde_compat_conn_set_property;
	funcs->atomic_get_property = dpu_sde_compat_conn_get_property;
	conn->funcs = funcs;
	return 0;
}

static int init_conn_sde_props(struct drm_device *dev,
			       struct drm_connector *conn)
{
	struct drm_display_mode *mode;
	char *buf;
	int len = 0;
	int ret;

	buf = kzalloc(SDE_COMPAT_BLOB_SIZE, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;

	if (conn->connector_type == DRM_MODE_CONNECTOR_DSI) {
		len += scnprintf(buf + len, SDE_COMPAT_BLOB_SIZE - len,
				 "display type=primary\n"
				 "display config=split display\n"
				 "panel name=pipa_nt36532\n"
				 "panel mode=video\n"
				 "qsync support=false\n"
				 "dfps support=false\n"
				 "dyn bitclk support=false\n"
				 "panel orientation=none\n"
				 "backlight type=dcs\n");
	} else {
		len += scnprintf(buf + len, SDE_COMPAT_BLOB_SIZE - len,
				 "display type=virtual\n"
				 "display config=single display\n");
	}

	ret = attach_immutable_blob(dev, &conn->base, "capabilities", buf, len + 1);
	if (ret) {
		kfree(buf);
		return ret;
	}

	len = 0;
	list_for_each_entry(mode, &conn->modes, head) {
		len += scnprintf(buf + len, SDE_COMPAT_BLOB_SIZE - len,
				 "mode_name=%s\n"
				 "bit_clk_rate=0\n"
				 "topology=sde_dualpipe_dscmerge\n"
				 "mdp_transfer_time_us=0\n",
				 mode->name);
	}
	if (!len) {
		len += scnprintf(buf, SDE_COMPAT_BLOB_SIZE,
				 "mode_name=1800x2880x120x0\n"
				 "bit_clk_rate=0\n"
				 "topology=sde_dualpipe_dscmerge\n"
				 "mdp_transfer_time_us=0\n");
	}

	ret = attach_immutable_blob(dev, &conn->base, "mode_properties", buf, len + 1);
	kfree(buf);
	if (ret)
		return ret;

	ret = hook_conn_funcs(dev, conn);
	if (ret)
		return ret;

	get_or_create_range(dev, &conn->base, &conn_store,
			    "sde_drm_roi_v1", 0, U64_MAX, 0);
	return 0;
}

int dpu_sde_compat_plane_set_property(struct drm_plane *plane,
				      struct drm_plane_state *state,
				      struct drm_property *property,
				      uint64_t val)
{
	if (!store_has_prop(&plane_store, property))
		return -EINVAL;

	if (!strcmp(property->name, "input_fence")) {
		int fd = (int)val;

		if (fd > 0) {
			struct dma_fence *fence = sync_file_get_fence(fd);

			if (fence) {
				dma_fence_put(state->fence);
				state->fence = fence;
			}
		}
		return 0;
	}

	if (!strcmp(property->name, "blend_op")) {
		switch (val) {
		case 0:
			state->pixel_blend_mode = DRM_MODE_BLEND_PIXEL_NONE;
			break;
		case 1:
			state->pixel_blend_mode = DRM_MODE_BLEND_PREMULTI;
			break;
		case 2:
			state->pixel_blend_mode = DRM_MODE_BLEND_COVERAGE;
			break;
		}
		return 0;
	}

	return 0;
}

int dpu_sde_compat_plane_get_property(struct drm_plane *plane,
				      const struct drm_plane_state *state,
				      struct drm_property *property,
				      uint64_t *val)
{
	if (store_has_prop(&plane_store, property)) {
		*val = 0;
		return 0;
	}
	return -EINVAL;
}

int dpu_sde_compat_crtc_set_property(struct drm_crtc *crtc,
				     struct drm_crtc_state *state,
				     struct drm_property *property,
				     uint64_t val)
{
	if (store_has_prop(&crtc_store, property))
		return 0;
	return -EINVAL;
}

int dpu_sde_compat_crtc_get_property(struct drm_crtc *crtc,
				     const struct drm_crtc_state *state,
				     struct drm_property *property,
				     uint64_t *val)
{
	if (!store_has_prop(&crtc_store, property))
		return -EINVAL;

	if (!strcmp(property->name, "output_fence"))
		*val = ~0ULL;
	else
		*val = 0;
	return 0;
}

int dpu_sde_compat_init(struct drm_device *dev)
{
	struct msm_drm_private *priv = dev->dev_private;
	struct dpu_kms *dpu_kms = to_dpu_kms(priv->kms);
	struct drm_plane *plane;
	struct drm_crtc *crtc;
	struct drm_connector *conn;
	struct drm_connector_list_iter conn_iter;
	int ret;

	if (!of_machine_is_compatible("xiaomi,pipa"))
		return 0;

	drm_for_each_plane(plane, dev) {
		ret = init_plane_sde_props(dev, dpu_kms, plane);
		if (ret) {
			DRM_ERROR("sde-compat plane %u failed: %d\n",
				  plane->base.id, ret);
			return ret;
		}
	}

	drm_for_each_crtc(crtc, dev) {
		ret = init_crtc_sde_props(dev, dpu_kms, crtc);
		if (ret) {
			DRM_ERROR("sde-compat crtc %u failed: %d\n",
				  crtc->base.id, ret);
			return ret;
		}
	}

	drm_connector_list_iter_begin(dev, &conn_iter);
	drm_for_each_connector_iter(conn, &conn_iter) {
		ret = init_conn_sde_props(dev, conn);
		if (ret) {
			drm_connector_list_iter_end(&conn_iter);
			DRM_ERROR("sde-compat conn %u failed: %d\n",
				  conn->base.id, ret);
			return ret;
		}
	}
	drm_connector_list_iter_end(&conn_iter);

	DRM_INFO("pipa sde-compat DRM properties attached\n");
	return 0;
}
