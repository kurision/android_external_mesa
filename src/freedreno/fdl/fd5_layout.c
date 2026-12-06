/*
 * Copyright © 2018 Rob Clark <robclark@freedesktop.org>
 * Copyright © 2018-2019 Google, Inc.
 * SPDX-License-Identifier: MIT
 *
 * Authors:
 *    Rob Clark <robclark@freedesktop.org>
 */

#include <stdio.h>

#include "fd5_hw.h"
#include "freedreno_layout.h"

bool
fdl5_layout_ubwc_rgba8888(struct fdl_layout *layout,
                       const struct fdl_image_params *params)
{
   if (params->format != PIPE_FORMAT_R8G8B8A8_UNORM ||
       params->nr_samples != 1 || params->mip_levels != 1 ||
       params->depth0 != 1 || params->array_size != 1 || params->is_3d ||
       params->width0 == 0 || params->height0 == 0 ||
       params->width0 > 16384 || params->height0 > 16384)
      return false;

   *layout = (struct fdl_layout) {
      .ubwc = true,
      .layer_first = true,
      .tile_all = true,
      .tile_mode = TILE5_3,
      .cpp = 4,
      .cpp_shift = 2,
      .width0 = params->width0,
      .height0 = params->height0,
      .depth0 = 1,
      .mip_levels = 1,
      .nr_samples = 1,
      .format = params->format,
      .base_align = UBWC_PLANE_SIZE_ALIGNMENT,
   };
   fdl_set_pitchalign(layout, 8);

   /* The DRM modifier starts with the flags plane. Each flag covers
    * 16x4 RGBA pixels, with flags arranged in 64x16 macrotiles.
    */
   layout->ubwc_width0 = DIV_ROUND_UP(params->width0, 16);
   uint32_t flags_pitch = fdl_ubwc_pitch(layout, 0);
   uint32_t flags_rows = align(DIV_ROUND_UP(params->height0, 4), 16);
   uint32_t flags_size = align(flags_pitch * flags_rows, UBWC_PLANE_SIZE_ALIGNMENT);
   uint32_t color_size =
      align(layout->pitch0 * align(params->height0, 16), UBWC_PLANE_SIZE_ALIGNMENT);

   layout->ubwc_slices[0].size0 = flags_size;
   layout->slices[0] = (struct fdl_slice) {
      .offset = flags_size,
      .size0 = color_size,
   };
   layout->ubwc_layer_size = flags_size;
   layout->layer_size = color_size;
   layout->size = flags_size + color_size;
   return true;
}

void
fdl5_layout_image(struct fdl_layout *layout, const struct fdl_image_params *params)
{
   memset(layout, 0, sizeof(*layout));

   assert(params->nr_samples > 0);
   assert(!params->ubwc && !params->force_ubwc);

   layout->width0 = params->width0;
   layout->height0 = params->height0;
   layout->depth0 = params->depth0;

   layout->cpp = util_format_get_blocksize(params->format);
   layout->cpp *= params->nr_samples;
   layout->cpp_shift = ffs(layout->cpp) - 1;

   layout->format = params->format;
   layout->nr_samples = params->nr_samples;
   layout->layer_first = !params->is_3d;

   layout->tile_mode = params->tile_mode;
   layout->linear_fallback_threshold_texels = FDL_LINEAR_FALLBACK_THRESHOLD;

   uint32_t heightalign = layout->cpp == 1 ? 32 : 16;
   /* in layer_first layout, the level (slice) contains just one
    * layer (since in fact the layer contains the slices)
    */
   uint32_t layers_in_level = layout->layer_first ? 1 : params->array_size;

   /* use 128 pixel alignment for cpp=1 and cpp=2 */
   if (layout->cpp < 4 && layout->tile_mode)
      fdl_set_pitchalign(layout, fdl_cpp_shift(layout) + 7);
   else
      fdl_set_pitchalign(layout, fdl_cpp_shift(layout) + 6);

   for (uint32_t level = 0; level < params->mip_levels; level++) {
      uint32_t depth = u_minify(params->depth0, level);
      struct fdl_slice *slice = &layout->slices[level];
      uint32_t tile_mode = fdl_tile_mode(layout, level);
      uint32_t pitch = fdl_pitch(layout, level);
      uint32_t nblocksy =
         util_format_get_nblocksy(params->format, u_minify(params->height0, level));

      if (tile_mode) {
         nblocksy = align(nblocksy, heightalign);
      } else {
         /* The blits used for mem<->gmem work at a granularity of
          * 32x32, which can cause faults due to over-fetch on the
          * last level.  The simple solution is to over-allocate a
          * bit the last level to ensure any over-fetch is harmless.
          * The pitch is already sufficiently aligned, but height
          * may not be:
          */
         if (level == params->mip_levels - 1)
            nblocksy = align(nblocksy, 32);
      }

      slice->offset = layout->size;

      /* 1d array and 2d array textures must all have the same layer size
       * for each miplevel on a3xx. 3d textures can have different layer
       * sizes for high levels, but the hw auto-sizer is buggy (or at least
       * different than what this code does), so as soon as the layer size
       * range gets into range, we stop reducing it.
       */
      if (params->is_3d) {
         if (level <= 1 || layout->slices[level - 1].size0 > 0xf000) {
            slice->size0 = align(nblocksy * pitch, 4096);
         } else {
            slice->size0 = layout->slices[level - 1].size0;
         }
      } else {
         slice->size0 = nblocksy * pitch;
      }

      layout->size += slice->size0 * depth * layers_in_level;
   }

   if (layout->layer_first) {
      layout->layer_size = align64(layout->size, 4096);
      layout->size = layout->layer_size * params->array_size;
   }
}
