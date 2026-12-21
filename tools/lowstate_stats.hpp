#pragma once

#include <unitree/idl/go2/LowState_.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <ostream>

// Compare consecutive DDS samples, without discarding or retiming any of them.
struct LowStateStats {
    using State = unitree_go::msg::dds_::LowState_;
    using Clock = std::chrono::steady_clock;
    State latest{};
    unsigned count = 0, invalid = 0, equal = 0, backwards = 0;
    unsigned equal_q_changed = 0, equal_dq_changed = 0, equal_identical = 0;
    unsigned equal_imu_unchanged = 0, other_imu_unchanged = 0;
    unsigned repeat_run = 0, max_repeat_run = 0;
    Clock::time_point last_rx{}, last_tick_change{}, last_imu_change{};
    Clock::duration max_rx_gap{}, max_tick_gap{}, max_imu_gap{};

    void account_until(Clock::time_point now) {
        if (!count) return;  // Exclude DDS discovery before the first sample.
        max_rx_gap = std::max(max_rx_gap, now - last_rx);
        max_tick_gap = std::max(max_tick_gap, now - last_tick_change);
        max_imu_gap = std::max(max_imu_gap, now - last_imu_change);
    }

    void add(const State& s, Clock::time_point now) {
        account_until(now);
        const bool same_tick = count && s.tick() == latest.tick();
        const bool same_imu = count && s.imu_state() == latest.imu_state();
        if (!same_tick) last_tick_change = now;
        if (!same_imu) last_imu_change = now;
        if (count && s.tick() < latest.tick()) ++backwards;
        repeat_run = same_tick ? repeat_run + 1 : 0;
        max_repeat_run = std::max(max_repeat_run, repeat_run);

        bool q_changed = false, dq_changed = false;
        for (int j = 0; j < 12; ++j) {
            const auto& m = s.motor_state()[j];
            if (!std::isfinite(m.q()) || !std::isfinite(m.dq())) ++invalid;
            q_changed |= m.q() != latest.motor_state()[j].q();
            dq_changed |= m.dq() != latest.motor_state()[j].dq();
        }
        for (auto x : s.imu_state().quaternion()) if (!std::isfinite(x)) ++invalid;
        for (auto x : s.imu_state().gyroscope()) if (!std::isfinite(x)) ++invalid;
        if (same_tick) {
            ++equal;
            equal_q_changed += q_changed;
            equal_dq_changed += dq_changed;
            equal_imu_unchanged += same_imu;
            equal_identical += s == latest;
        } else if (same_imu) {
            ++other_imu_unchanged;
        }
        latest = s;
        last_rx = now;
        ++count;
    }

    unsigned nonmonotonic() const { return equal + backwards; }

    void report(std::ostream& out) const {
        using Ms = std::chrono::duration<double, std::milli>;
        out << "samples=" << count << " equal_tick=" << equal << " backwards=" << backwards
            << " max_repeat_run=" << max_repeat_run << " equal_identical=" << equal_identical
            << " equal_q_changed=" << equal_q_changed << " equal_dq_changed=" << equal_dq_changed
            << " equal_imu_unchanged=" << equal_imu_unchanged
            << " other_imu_unchanged=" << other_imu_unchanged << '\n'
            << "max_rx_gap_ms=" << Ms(max_rx_gap).count()
            << " max_tick_change_gap_ms=" << Ms(max_tick_gap).count()
            << " max_imu_change_gap_ms=" << Ms(max_imu_gap).count() << '\n';
    }
};
