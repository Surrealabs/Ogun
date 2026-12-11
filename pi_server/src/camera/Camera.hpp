#pragma once
// ============================================================
//  Camera — build-time selection of the camera subsystem
//
//  ROVER_WITH_CAMERA=1 (default, also when undefined): the real
//  V4L2 + MJPEG CameraStream.
//  ROVER_WITH_CAMERA=0 (cmake -DROVER_WITH_CAMERA=OFF): a no-op
//  CameraStream with the same interface, so call sites need no
//  #if and the build needs neither libjpeg nor V4L2. The power
//  state's cameras_on flag then only tracks what was requested.
// ============================================================
#ifndef ROVER_WITH_CAMERA
#define ROVER_WITH_CAMERA 1
#endif

#if ROVER_WITH_CAMERA
#include "camera/CameraStream.hpp"
#else
#include <cstdint>
#include <string>
#include <vector>

class CameraStream {
public:
    CameraStream(const std::string&, uint16_t, int, int, int, int) {}

    bool start() { return false; }
    void stop() {}
    bool isRunning() const { return false; }
    std::vector<uint8_t> latestFrame() const { return {}; }
};
#endif
