/*
 * Copyright (C) 2019 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "ExynosDeviceFbInterface.h"
#include "ExynosHWCHelper.h"
#include "ExynosHWCDebug.h"
#include "DeconFbHeader.h"
#include "ExynosDisplayFbInterface.h"

#include <cutils/uevent.h>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fcntl.h>

#include <sys/eventfd.h>
#include <unistd.h>
#include <vector>

extern update_time_info updateTimeInfo;

/*
 * Kernel layout of the fbdev EXYNOS_DISP_RESTRICTIONS argument (e.g. exynos9820
 * dpu20 dpp.h). The common dpp_ch_restriction gained port/dpuf_id for the DRM
 * restrictions property; fbdev kernels don't have them, so the ioctl size
 * (encoded in the command) would not match and the kernel rejects the call.
 */
struct dpp_ch_restriction_fb {
    int id;
    unsigned long attr;
    struct dpp_restriction restriction;
    u32 reserved[4];
};

struct dpp_restrictions_info_fb {
    u32 ver;
    struct dpp_ch_restriction_fb dpp_ch[MAX_DPP_CNT];
    int dpp_cnt;
    u32 reserved[4];
};

#define EXYNOS_DISP_RESTRICTIONS_FB _IOW('F', 261, struct dpp_restrictions_info_fb)

/* Retry only failed endpoints. A permanently absent external node must not
 * create a tight poll loop or a permanent high-frequency wakeup source. */
struct FbEventRetry {
    using Clock = std::chrono::steady_clock;
    using Seconds = std::chrono::seconds;
    Clock::time_point next = Clock::time_point::min();
    Seconds delay{1};

    void failed(Clock::time_point now) {
        next = now + delay;
        delay = std::min(delay * 2, Seconds(30));
    }
    void opened() { delay = Seconds(1); }
};

static int open_fb_uevent_socket() {
    // Own the socket, rather than permanently disabling the process-global
    // legacy socket on error. libcutils authenticates kernel multicast.
    const int fd = uevent_open_socket(64 * 1024, true);
    if (fd < 0)
        return -1;
    const int flags = fcntl(fd, F_GETFL);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0 ||
        fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

/* Read and acknowledge the event on the same open file description that
 * was polled. A separate display query must not consume this notification. */
static int read_fb_vsync_event(int fd, uint64_t &timestamp) {
    char buf[256] = {};
    ssize_t ret;
    timestamp = 0;
    do {
        ret = pread(fd, buf, sizeof(buf) - 1, 0);
    } while (ret < 0 && errno == EINTR);
    if (ret <= 0)
        return ret < 0 ? -errno : -EIO;
    if (!strchr(buf, '\n') || buf[0] < '0' || buf[0] > '9')
        return 0;
    char *end = nullptr;
    errno = 0;
    const uint64_t value = strtoull(buf, &end, 10);
    if (errno != ERANGE && end != buf && (*end == ' ' || *end == '\n'))
        timestamp = value;
    return 0;
}

void ExynosDeviceFbInterface::hwcEventHandlerThread() {
    char uevent_desc[4096] = {};
    setpriority(PRIO_PROCESS, 0, HAL_PRIORITY_URGENT_DISPLAY);
    using Clock = FbEventRetry::Clock;

    std::vector<struct pollfd> fds = {{-1, POLLIN, 0}, {mStopFd, POLLIN, 0}};
    std::vector<FbEventRetry> retry(2);
    std::vector<ExynosDisplayHandler> handlers;
    std::vector<std::string> paths;
    bool ueventAttempted = false;

    char ueventname_ext[MAX_DEV_NAME + 1];
    snprintf(ueventname_ext, sizeof(ueventname_ext), DP_UEVENT_NAME, DP_LINK_NAME);

    for (const auto &entry : mVsyncHandlers) {
        auto path = ExynosDisplayFbInterface::vsyncNodePath(entry.first);
        if (path.empty() || !entry.second.handle)
            continue;
        handlers.push_back(entry.second);
        paths.push_back(std::move(path));
        fds.push_back({-1, POLLPRI, 0});
        retry.emplace_back();
    }

    auto retire = [&](size_t i) {
        if (fds[i].fd >= 0)
            close(fds[i].fd);
        fds[i].fd = -1;
        retry[i].failed(Clock::now());
    };

    while (mEventHandlerRunning) {
        auto now = Clock::now();
        int timeout = mStopFd < 0 ? 1000 : -1;
        for (size_t i = 0; i < fds.size() && mEventHandlerRunning; ++i) {
            if (i == 1 || fds[i].fd >= 0)
                continue;
            if (retry[i].next <= now) {
                int fd = i == 0 ? open_fb_uevent_socket() :
                    open(paths[i - 2].c_str(), O_RDONLY | O_CLOEXEC);
                if (fd >= 0 && i != 0) {
                    uint64_t ignored;
                    if (read_fb_vsync_event(fd, ignored) != 0) {
                        close(fd);
                        fd = -1;
                    }
                }
                if (fd >= 0) {
                    fds[i].fd = fd;
                    retry[i].opened();
                    // Reconcile a hotplug event lost while the socket was down.
                    if (i == 0 && ueventAttempted && mHotplugHandler && mEventHandlerRunning)
                        mHotplugHandler->handleHotplug();
                } else {
                    retry[i].failed(Clock::now());
                }
                if (i == 0)
                    ueventAttempted = true;
            }
            if (fds[i].fd < 0) {
                const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                    retry[i].next - Clock::now()).count();
                const int wait = static_cast<int>(std::max<int64_t>(1, remaining));
                timeout = timeout < 0 ? wait : std::min(timeout, wait);
            }
        }
        if (!mEventHandlerRunning)
            break;
        int err = poll(fds.data(), fds.size(), timeout);
        if (err < 0) {
            if (errno == EINTR)
                continue;
            ALOGE("error in event thread: %s", strerror(errno));
            break;
        }
        if (!mEventHandlerRunning || (fds[1].revents & POLLIN))
            break;
        if (err == 0)
            continue;

        if (fds[0].revents & (POLLNVAL | POLLHUP)) {
            retire(0);
        } else if (fds[0].revents & (POLLIN | POLLERR)) {
            const int len = uevent_kernel_multicast_recv(fds[0].fd, uevent_desc,
                                                         sizeof(uevent_desc) - 2);
            if (len > 0 && static_cast<size_t>(len) < sizeof(uevent_desc)) {
                uevent_desc[len] = '\0';
                if (!strcmp(uevent_desc, ueventname_ext) && mHotplugHandler) {
                    mHotplugHandler->handleHotplug();
                    // A newly connected output may have just recreated its node.
                    for (size_t i = 2; i < fds.size(); ++i)
                        if (fds[i].fd < 0)
                            retry[i].next = Clock::now();
                }
            } else if (len < 0 && (errno == ENOBUFS || errno == EBADF ||
                       errno == ENODEV || (fds[0].revents & POLLERR))) {
                retire(0);
            }
        }

        // POLLERR accompanies a normal sysfs POLLPRI notification. Retire
        // only on hangup/invalid fd, a failed read, or a standalone error.
        for (size_t i = 2; i < fds.size() && mEventHandlerRunning; ++i) {
            const auto events = fds[i].revents;
            if (events & (POLLNVAL | POLLHUP)) {
                retire(i);
            } else if (events & POLLPRI) {
                uint64_t timestamp;
                if (read_fb_vsync_event(fds[i].fd, timestamp) != 0)
                    retire(i);
                else if (timestamp)
                    handlers[i - 2].handle->handleVsync(timestamp);
            } else if (events & POLLERR) {
                retire(i);
            }
        }
    }
    for (size_t i = 0; i < fds.size(); ++i)
        if (i != 1 && fds[i].fd >= 0)
            close(fds[i].fd);
}

ExynosDeviceFbInterface::ExynosDeviceFbInterface() {
    mType = INTERFACE_TYPE_FB;
}

ExynosDeviceFbInterface::~ExynosDeviceFbInterface() {
    stopEventHandler();
    if (mStopFd >= 0)
        close(mStopFd);
}

void ExynosDeviceFbInterface::stopEventHandler() {
    mEventHandlerRunning = false;
    if (mStopFd >= 0) {
        uint64_t value = 1;
        ssize_t ret;
        do {
            ret = write(mStopFd, &value, sizeof(value));
        } while (ret < 0 && errno == EINTR);
    }
    if (mEventHandlerThread.joinable())
        mEventHandlerThread.join();
}

void ExynosDeviceFbInterface::init(void *deviceData, size_t &deviceDataSize) {
    /* Fb interface doesn't have data to pass to display interface */
    deviceDataSize = 0;
}

int32_t ExynosDeviceFbInterface::getRestrictions(struct dpp_restrictions_info_v2 *&restrictions, uint32_t otfMPPSize) {
    struct dpp_restrictions_info_fb dpuInfo = {};
    struct dpp_restrictions_info_v2 validated = {};
    struct dpp_restrictions_info_v2 *dpuInfoV2 = &validated;
    int32_t ret = 0;

    if (otfMPPSize <= MAX_DPP_CNT) {
        ret = ioctl(mDisplayFd, EXYNOS_DISP_RESTRICTIONS_FB, &dpuInfo);
        if (ret < 0) {
            ALOGI("EXYNOS_DISP_RESTRICTIONS ioctl failed: ret = %d, %s", ret, strerror(errno));
            return ret;
        }
        if (dpuInfo.dpp_cnt < 0 || dpuInfo.dpp_cnt > MAX_DPP_CNT) {
            ALOGE("EXYNOS_DISP_RESTRICTIONS: invalid dpp_cnt %d", dpuInfo.dpp_cnt);
            return -EINVAL;
        }
        dpuInfoV2->ver = dpuInfo.ver;
        dpuInfoV2->dpp_cnt = dpuInfo.dpp_cnt;
        for (int i = 0; i < dpuInfo.dpp_cnt; i++) {
            dpuInfoV2->dpp_ch[i].id = dpuInfo.dpp_ch[i].id;
            /* no TDM info on fbdev: keep -1 so initTDMInfo() is skipped */
            dpuInfoV2->dpp_ch[i].port = -1;
            dpuInfoV2->dpp_ch[i].dpuf_id = -1;
            dpuInfoV2->dpp_ch[i].attr = dpuInfo.dpp_ch[i].attr;
            dpuInfoV2->dpp_ch[i].restriction = dpuInfo.dpp_ch[i].restriction;
        }
    } else {
        ret = ioctl(mDisplayFd, EXYNOS_DISP_RESTRICTIONS_V2, dpuInfoV2);
        if (ret < 0) {
            ALOGI("EXYNOS_DISP_RESTRICTIONS ioctl failed: ret = %d, %s", ret, strerror(errno));
            return ret;
        }
    }

    if (dpuInfoV2->dpp_cnt < 0 || dpuInfoV2->dpp_cnt > MAX_DPP_CNT_V2) {
        ALOGE("EXYNOS_DISP_RESTRICTIONS: invalid dpp_cnt %d", dpuInfoV2->dpp_cnt);
        return -EINVAL;
    }
    for (int i = 0; i < dpuInfoV2->dpp_cnt; i++) {
        const int count = dpuInfoV2->dpp_ch[i].restriction.format_cnt;
        if (count < 0 || count > MAX_FMT_CNT) {
            ALOGE("EXYNOS_DISP_RESTRICTIONS: invalid format_cnt %d", count);
            return -EINVAL;
        }
    }

    /* Convert dpu format to hal format */
    for (int i = 0; i < dpuInfoV2->dpp_cnt; i++) {
        uint32_t halFormatNum = 0;
        u32 halFormats[MAX_FMT_CNT] = {0};
        dpp_restriction r = dpuInfoV2->dpp_ch[i].restriction;
        for (int j = 0; j < r.format_cnt; j++) {
            uint32_t halFormat = DpuFormatToHalFormat(r.format[j]);
            if (halFormat != HAL_PIXEL_FORMAT_EXYNOS_UNDEFINED) {
                halFormats[halFormatNum] = halFormat;
                halFormatNum++;
            }
        }
        dpuInfoV2->dpp_ch[i].restriction.format_cnt = halFormatNum;
        memcpy(dpuInfoV2->dpp_ch[i].restriction.format, halFormats, sizeof(halFormats));
        if (hwcCheckDebugMessages(eDebugAttrSetting))
            printDppRestriction(dpuInfoV2->dpp_ch[i]);
    }
    mDPUInfo.dpuInfo = validated;
    restrictions = &mDPUInfo.dpuInfo;
    return ret;
}

void ExynosDeviceFbInterface::registerHotplugHandler(ExynosHotplugHandler *param) {
    if (mEventHandlerThread.joinable() || !mEventHandlerRunning)
        return;
    mHotplugHandler = param;
    mStopFd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (mStopFd < 0)
        ALOGE("Failed to create event stop descriptor: %s", strerror(errno));
    /** Event handler thread creation **/
    mEventHandlerThread = std::thread(&ExynosDeviceFbInterface::hwcEventHandlerThread, this);
}
