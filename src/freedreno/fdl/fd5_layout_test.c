/*
 * Copyright © 2020 Google LLC
 * SPDX-License-Identifier: MIT
 */

#include "common/fd5_hw.h"
#include "freedreno_layout.h"
#include "fd_layout_test.h"

#include <stdio.h>

/* Testcases generated from cffdump --script texturator-to-unit-test-5xx.lua
 * on a Pixel 2
 */
static const struct testcase testcases[] = {
   /* Basic POT, non-UBWC layout test */
   {
      .format = PIPE_FORMAT_R9G9B9E5_FLOAT,
      .layout =
         {
            .tile_mode = TILE5_3,
            .width0 = 32,
            .height0 = 32,
            .slices =
               {
                  {.offset = 0, .pitch = 256},
                  {.offset = 8192, .pitch = 256},
                  {.offset = 12288, .pitch = 256},
                  {.offset = 14336, .pitch = 256},
                  {.offset = 15360, .pitch = 256},
                  {.offset = 15872, .pitch = 256},
               },
         },
   },

   /* Some 3D cases of sizes from the CTS, when I was suspicious of our 3D
    * layout.
    */
   {
      .format = PIPE_FORMAT_R9G9B9E5_FLOAT,
      .is_3d = true,
      .layout =
         {
            .tile_mode = TILE5_3,
            .ubwc = false,
            .width0 = 59,
            .height0 = 37,
            .depth0 = 11,
            .slices =
               {
                  {.offset = 0, .pitch = 256},
                  {.offset = 135168, .pitch = 256},
                  {.offset = 176128, .pitch = 256},
                  {.offset = 192512, .pitch = 256},
                  {.offset = 200704, .pitch = 256},
                  {.offset = 208896, .pitch = 256},
               },
         },
   },
   {
      .format = PIPE_FORMAT_R32G32_FLOAT,
      .is_3d = true,
      .layout =
         {
            .tile_mode = TILE5_3,
            .ubwc = false,
            .width0 = 63,
            .height0 = 29,
            .depth0 = 11,
            .slices =
               {
                  {.offset = 0, .pitch = 512},
                  {.offset = 180224, .pitch = 512},
                  {.offset = 221184, .pitch = 512},
                  {.offset = 237568, .pitch = 512},
                  {.offset = 245760, .pitch = 512},
                  {.offset = 253952, .pitch = 512},
               },
         },
   },
};

static bool
test_ubwc_rgba8888(void)
{
   struct fdl_image_params params = {
      .format = PIPE_FORMAT_R8G8B8A8_UNORM,
      .width0 = 800,
      .height0 = 1280,
      .depth0 = 1,
      .mip_levels = 1,
      .array_size = 1,
      .nr_samples = 1,
   };
   struct fdl_layout layout;

   if (!fdl5_layout_ubwc_rgba8888(&layout, &params) ||
       !fdl_ubwc_enabled(&layout, 0) ||
       fdl_pitch(&layout, 0) != 3328 ||
       fdl_ubwc_pitch(&layout, 0) != 64 ||
       fdl_ubwc_offset(&layout, 0, 0) != 0 ||
       fdl_surface_offset(&layout, 0, 0) != 0x5000 ||
       layout.size != 0x415000) {
      fprintf(stderr, "UBWC RGBA8888 panel layout mismatch\n");
      return false;
   }

   params.width0 = 1041;
   params.height0 = 129;
   if (!fdl5_layout_ubwc_rgba8888(&layout, &params) ||
       fdl_pitch(&layout, 0) != 4352 ||
       fdl_ubwc_pitch(&layout, 0) != 128 ||
       fdl_surface_offset(&layout, 0, 0) != 0x2000 ||
       layout.size != 0x9b000) {
      fprintf(stderr, "UBWC RGBA8888 macrotile boundary layout mismatch\n");
      return false;
   }

   params.nr_samples = 4;
   if (fdl5_layout_ubwc_rgba8888(&layout, &params)) {
      fprintf(stderr, "Unexpected UBWC RGBA8888 multisample support\n");
      return false;
   }
   return true;
}

int
main(int argc, char **argv)
{
   int ret = !test_ubwc_rgba8888();

   struct fd_dev_id a540_dev_id = {
      .gpu_id = 540,
   };
   for (int i = 0; i < ARRAY_SIZE(testcases); i++) {
      if (!fdl_test_layout(&testcases[i], &a540_dev_id))
         ret = 1;
   }

   return ret;
}
