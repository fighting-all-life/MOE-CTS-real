// Copyright (c) 2025, Unitree Robotics Co., Ltd.
// All rights reserved.

#pragma once

#include <chrono>
#include "FSMState.h"
#include "Posture.h"

class State_FixStand : public FSMState
{
    using Clock = std::chrono::steady_clock;
public:
    explicit State_FixStand(int state)
        : FSMState(state, state == FSMMode::Crouch ? "Crouch" : "FixStand"),
          path_(state == FSMMode::Crouch,
              param::config["FSM"]["FixStand"]["ts"].as<std::vector<float>>(),
              param::config["FSM"]["FixStand"]["qs"].as<std::vector<Posture::Joints>>())
    {
        auto cfg = param::config["FSM"]["FixStand"];
        kp_ = cfg["kp"].as<Posture::Joints>();
        kd_ = cfg["kd"].as<Posture::Joints>();
        if (kp_.size() != 12 || kd_.size() != 12)
            throw std::invalid_argument("Expected 12 FixStand gains");
    }

    void enter() override
    {
        Posture::Joints measured(12);
        for (int i = 0; i < 12; ++i) {
            auto& motor = lowcmd->msg_.motor_cmd()[i];
            measured[i] = lowstate->msg_.motor_state()[i].q();
            motor.q() = measured[i];
            motor.kp() = kp_[i];
            motor.kd() = kd_[i];
            motor.dq() = motor.tau() = 0;
        }
        path_.begin(measured);
        start_ = Clock::now();
    }

    void run() override
    {
        const std::chrono::duration<float> elapsed = Clock::now() - start_;
        auto q = path_.sample(elapsed.count());
        for (int i = 0; i < 12; ++i)
            lowcmd->msg_.motor_cmd()[i].q() = q[i];
    }

    bool complete() const { return path_.complete(); }

private:
    Clock::time_point start_;
    Posture path_;
    Posture::Joints kp_, kd_;
};
