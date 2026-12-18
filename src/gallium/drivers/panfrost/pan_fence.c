/*
 * Copyright (c) 2022 Amazon.com, Inc. or its affiliates.
 * Copyright (C) 2008 VMware, Inc.
 * Copyright (C) 2014 Broadcom
 * Copyright (C) 2018 Alyssa Rosenzweig
 * Copyright (C) 2019 Collabora, Ltd.
 * Copyright (C) 2012 Rob Clark <robclark@freedesktop.org>
 * SPDX-License-Identifier: MIT
 */

#include "pan_fence.h"
#include "pan_context.h"
#include "pan_screen.h"

#include <limits.h>
#include <unistd.h>

#include "util/libsync.h"
#include "util/os_file.h"
#include "util/os_time.h"
#include "util/u_debug.h"
#include "util/u_inlines.h"
#include "kmod/pan_kmod.h"
#ifdef HAVE_PAN_KMOD_KBASE
#include "kmod/kbase_csf.h"
#include "drm-uapi/mali_kbase_ioctl.h"
#endif

#ifdef HAVE_PAN_KMOD_KBASE
bool
panfrost_kbase_sync_fd_enabled(void)
{
   return debug_get_bool_option("PANFROST_KBASE_SYNC_FD", true);
}
#endif

void
panfrost_fence_reference(struct pipe_screen *pscreen,
                         struct pipe_fence_handle **ptr,
                         struct pipe_fence_handle *fence)
{
   struct panfrost_device *dev = pan_device(pscreen);
   struct pipe_fence_handle *old = *ptr;

   if (pipe_reference(&old->reference, &fence->reference)) {
#ifdef HAVE_PAN_KMOD_KBASE
      if (panfrost_is_kbase(dev)) {
         if (old->kbase_sync_fd >= 0) {
            close(old->kbase_sync_fd);
            old->kbase_sync_fd = -1;
         }
         if (old->kbase_queue)
            kbase_csf_queue_unref(old->kbase_queue);
      } else
#endif
      {
         pan_kmod_sync_destroy(dev->kmod.dev, old->syncobj);
      }
      free(old);
   }

   *ptr = fence;
}

bool
panfrost_fence_finish(struct pipe_screen *pscreen, struct pipe_context *ctx,
                      struct pipe_fence_handle *fence, uint64_t timeout)
{
   struct panfrost_device *dev = pan_device(pscreen);
   int ret;

   if (fence->signaled)
      return true;

#ifdef HAVE_PAN_KMOD_KBASE
   if (panfrost_is_kbase(dev)) {
      if (!fence->kbase_queue || !fence->kbase_target) {
         if (fence->kbase_sync_fd >= 0) {
            int timeout_ms;

            if (timeout == 0)
               timeout_ms = 0;
            else if (timeout == OS_TIMEOUT_INFINITE)
               timeout_ms = -1;
            else {
               uint64_t ms = (timeout + 999999) / 1000000;

               timeout_ms = ms > (uint64_t)INT_MAX ? INT_MAX : (int)ms;
            }

            if (sync_wait(fence->kbase_sync_fd, timeout_ms))
               return false;

            fence->signaled = true;
            return true;
         }

         fence->signaled = true;
         return true;
      }

      uint64_t abs_timeout;
      if (timeout == 0)
         abs_timeout = 0;
      else if (timeout == OS_TIMEOUT_INFINITE)
         abs_timeout = UINT64_MAX;
      else
         abs_timeout = os_time_get_absolute_timeout(timeout);

      ret = kbase_csf_wait(&fence->kbase_queue, 1, &fence->kbase_target,
                           abs_timeout);
      fence->signaled = (ret > 0 || (ret < 0 && errno == ECANCELED));
      return fence->signaled;
   }
#endif

   uint64_t abs_timeout = os_time_get_absolute_timeout(timeout);
   if (abs_timeout == OS_TIMEOUT_INFINITE)
      abs_timeout = INT64_MAX;

   ret = pan_kmod_sync_wait(dev->kmod.dev, &fence->syncobj, 1, abs_timeout,
                            DRM_SYNCOBJ_WAIT_FLAGS_WAIT_ALL, NULL);

   fence->signaled = (ret >= 0);
   return fence->signaled;
}

int
panfrost_fence_get_fd(struct pipe_screen *screen, struct pipe_fence_handle *f)
{
   struct panfrost_device *dev = pan_device(screen);
   int fd = -1;

#ifdef HAVE_PAN_KMOD_KBASE
   if (panfrost_is_kbase(dev)) {
      if (!panfrost_kbase_sync_fd_enabled())
         return -1;

      mtx_lock(&dev->kbase_fence_lock);

      if (f->kbase_sync_fd >= 0) {
         fd = os_dupfd_cloexec(f->kbase_sync_fd);
         mtx_unlock(&dev->kbase_fence_lock);
         return fd;
      }

      if (dev->kbase_fence_kcpu_failed || !dev->kmod.kbase_csf) {
         mtx_unlock(&dev->kbase_fence_lock);
         return -1;
      }

      bool need_wait = !f->signaled && f->kbase_queue && f->kbase_target > 0;
      struct kbase_csf_kcpu **kcpu = need_wait ? &dev->kbase_fence_pending_kcpu
                                               : &dev->kbase_fence_immediate_kcpu;

      if (!*kcpu) {
         *kcpu = kbase_csf_kcpu_create(dev->kmod.kbase_csf);
         if (!*kcpu) {
            dev->kbase_fence_kcpu_failed = true;
            mtx_unlock(&dev->kbase_fence_lock);
            return -1;
         }
      }

      int sync_fd = -1;

      if (need_wait) {
         uint64_t seqno_va = kbase_csf_queue_seqno_va(f->kbase_queue);

         if (!seqno_va || (seqno_va & 15)) {
            mtx_unlock(&dev->kbase_fence_lock);
            return -1;
         }

         struct base_cqs_wait_operation_info obj = {
            .addr = seqno_va,
            .val = f->kbase_target - 1,
            .operation = BASEP_CQS_WAIT_OPERATION_GT,
            .data_type = BASEP_CQS_DATA_TYPE_U64,
         };
         struct base_kcpu_command command = {
            .type = BASE_KCPU_COMMAND_TYPE_CQS_WAIT_OPERATION,
            .info.cqs_wait_operation = {
               .objs = (uint64_t)(uintptr_t)&obj,
               .nr_objs = 1,
            },
         };

         if (kbase_csf_kcpu_enqueue(*kcpu, &command)) {
            mtx_unlock(&dev->kbase_fence_lock);
            return -1;
         }
      }

      if (kbase_csf_kcpu_fence_signal(*kcpu, &sync_fd)) {
         if (sync_fd >= 0)
            close(sync_fd);
         mtx_unlock(&dev->kbase_fence_lock);
         return -1;
      }

      f->kbase_sync_fd = sync_fd;
      fd = os_dupfd_cloexec(sync_fd);
      mtx_unlock(&dev->kbase_fence_lock);
      return fd;
   }
#endif

   pan_kmod_sync_export_file(dev->kmod.dev, f->syncobj, &fd);
   return fd;
}

struct pipe_fence_handle *
panfrost_fence_from_fd(struct panfrost_context *ctx, int fd,
                       enum pipe_fd_type type)
{
   struct panfrost_device *dev = pan_device(ctx->base.screen);
   int ret;

   struct pipe_fence_handle *f = calloc(1, sizeof(*f));
   if (!f)
      return NULL;

#ifdef HAVE_PAN_KMOD_KBASE
   if (panfrost_is_kbase(dev)) {
      if (type != PIPE_FD_TYPE_NATIVE_SYNC || fd < 0) {
         mesa_loge("panfrost: unsupported fence FD import on kbase (type=%d, fd=%d)\n",
                   type, fd);
         goto err_free_fence;
      }

      f->kbase_sync_fd = os_dupfd_cloexec(fd);
      if (f->kbase_sync_fd < 0) {
         mesa_loge("panfrost: dup imported sync FD failed (errno=%d)\n", errno);
         goto err_free_fence;
      }

      pipe_reference_init(&f->reference, 1);
      return f;
   }
#endif

   if (type == PIPE_FD_TYPE_NATIVE_SYNC) {
      ret = pan_kmod_sync_create(dev->kmod.dev, 0, &f->syncobj);
      if (ret) {
         mesa_loge("create syncobj failed\n");
         goto err_free_fence;
      }

      ret = pan_kmod_sync_import_file(dev->kmod.dev, f->syncobj, fd);
      if (ret) {
         mesa_loge("import syncfile failed\n");
         goto err_destroy_syncobj;
      }
   } else {
      assert(type == PIPE_FD_TYPE_SYNCOBJ);
      ret = pan_kmod_sync_fd_to_handle(dev->kmod.dev, fd, &f->syncobj);
      if (ret) {
         mesa_loge("import syncobj FD failed\n");
         goto err_free_fence;
      }
   }

   pipe_reference_init(&f->reference, 1);

   return f;

err_destroy_syncobj:
   pan_kmod_sync_destroy(dev->kmod.dev, f->syncobj);
err_free_fence:
   free(f);
   return NULL;
}

struct pipe_fence_handle *
panfrost_fence_create(struct panfrost_context *ctx)
{
   struct panfrost_device *dev = pan_device(ctx->base.screen);
   int fd = -1, ret;

#ifdef HAVE_PAN_KMOD_KBASE
   if (panfrost_is_kbase(dev)) {
      struct pipe_fence_handle *f = calloc(1, sizeof(*f));
      if (!f)
         return NULL;

      pipe_reference_init(&f->reference, 1);
      if (ctx->csf.kbase_queue && ctx->csf.kbase_last_target > 0) {
         kbase_csf_queue_ref(ctx->csf.kbase_queue);
         f->kbase_queue = ctx->csf.kbase_queue;
         f->kbase_target = ctx->csf.kbase_last_target;
      } else {
         f->signaled = true;
      }
      f->kbase_sync_fd = -1;

      return f;
   }
#endif

   /* Snapshot the last rendering out fence. We'd rather have another
    * syncobj instead of a sync file, but this is all we get.
    * (HandleToFD/FDToHandle just gives you another syncobj ID for the
    * same syncobj).
    */
   ret = pan_kmod_sync_export_file(dev->kmod.dev, ctx->syncobj, &fd);
   if (ret || fd == -1) {
      mesa_loge("export failed\n");
      return NULL;
   }

   struct pipe_fence_handle *f =
      panfrost_fence_from_fd(ctx, fd, PIPE_FD_TYPE_NATIVE_SYNC);

   close(fd);

   return f;
}
