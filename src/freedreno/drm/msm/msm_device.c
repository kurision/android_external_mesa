/*
 * Copyright © 2012-2018 Rob Clark <robclark@freedesktop.org>
 * SPDX-License-Identifier: MIT
 *
 * Authors:
 *    Rob Clark <robclark@freedesktop.org>
 */

#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "msm_priv.h"

#include "util/detect_os.h"
#include "util/u_queue.h"
#if DETECT_OS_ANDROID
#include <sys/system_properties.h>
#endif

static void
msm_device_destroy(struct fd_device *dev)
{
}

static const struct fd_device_funcs funcs = {
   .bo_new = msm_bo_new,
   .bo_from_handle = msm_bo_from_handle,
   .handle_from_dmabuf = fd_handle_from_dmabuf_drm,
   .bo_from_dmabuf = fd_bo_from_dmabuf_drm,
   .bo_close_handle = fd_bo_close_handle_drm,
   .pipe_new = msm_pipe_new,
   .destroy = msm_device_destroy,
};

struct fd_device *
msm_device_new(int fd, drmVersionPtr version)
{
   struct msm_device *msm_dev;
   struct fd_device *dev;

   STATIC_ASSERT(FD_BO_PREP_READ == MSM_PREP_READ);
   STATIC_ASSERT(FD_BO_PREP_WRITE == MSM_PREP_WRITE);
   STATIC_ASSERT(FD_BO_PREP_NOSYNC == MSM_PREP_NOSYNC);

   msm_dev = calloc(1, sizeof(*msm_dev));
   if (!msm_dev)
      return NULL;

   dev = &msm_dev->base;
   dev->funcs = &funcs;
   dev->version = version->version_minor;

#if DETECT_OS_ANDROID
   /* Opt-in async submit thread (removed for msm upstream once drm/sched made
    * the submit ioctl non-blocking). On slow in-order cores the ioctl itself is
    * costly, and it runs under dev->submit_lock, which all contexts of the
    * process share: with two GL threads (HWUI + WebView's GPU thread) one
    * thread waits for the other's kernel submit. The thread moves the ioctl
    * off the GL threads and out of the lock.
    */
   char prop[PROP_VALUE_MAX];
   if (version->version_minor >= FD_VERSION_SOFTPIN &&
       __system_property_get("vendor.mesa.msm.threaded_submit", prop) == 1 &&
       prop[0] == '1') {
      /* Short name: the thread's comm is "<process>:sq0". */
      util_queue_init(&dev->submit_queue, "sq", 8, 1, 0, NULL);
   }
#endif

   if (version->version_minor >= FD_VERSION_CACHED_COHERENT) {
      /* The kernel is new enough to support MSM_BO_CACHED_COHERENT,
       * but that is not a guarantee that the device we are running
       * on supports it.  So do a test allocation to find out.
       */
      dev->has_cached_coherent = msm_common_is_memory_type_supported(
         fd, os_page_size, MSM_BO_CACHED_COHERENT);
   }

   dev->bo_size = sizeof(struct msm_bo);

   return dev;
}
