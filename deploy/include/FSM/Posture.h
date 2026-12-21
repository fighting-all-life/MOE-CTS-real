#pragma once

#include <utility>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include "LinearInterpolator.h"

// The first intermediate waypoint of the Go2 stand sequence is the folded pose.
class Posture
{
public:
    using Joints = std::vector<float>;
    Posture(bool crouch, std::vector<float> times, std::vector<Joints> poses)
        : crouch_(crouch), times_(std::move(times)), poses_(std::move(poses))
    {
        if (times_.size() != 3 || poses_.size() != 3 || times_[0] != 0 ||
            !(times_[1] > 0 && times_[2] > times_[1]) || !std::isfinite(times_[2]))
            throw std::invalid_argument("Expected FixStand times [0, folded, standing]");
        for (int k : {1, 2})
            if (poses_[k].size() != 12 || !std::all_of(poses_[k].begin(), poses_[k].end(),
                    [](float q){ return std::isfinite(q); }))
                throw std::invalid_argument("Expected 12 finite joint targets");
        if (crouch_) {
            times_[1] = times_.back();
            times_.pop_back();
            poses_.pop_back();
        }
        poses_[0].resize(12);
    }

    void begin(const Joints& measured)
    {
        if (measured.size() != 12) throw std::invalid_argument("Expected 12 measurements");
        poses_[0] = measured;
        complete_ = false;
    }

    Joints sample(float elapsed)
    {
        complete_ = elapsed >= times_.back();
        if (crouch_) {
            float u = std::clamp(elapsed / times_.back(), 0.f, 1.f);
            elapsed = times_.back() * u * u * (3.f - 2.f * u);
        }
        return linear_interpolate(elapsed, times_, poses_);
    }

    bool complete() const { return complete_; }

private:
    bool crouch_, complete_ = false;
    std::vector<float> times_;
    std::vector<Joints> poses_;
};
