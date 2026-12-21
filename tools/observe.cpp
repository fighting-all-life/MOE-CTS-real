// LowState only. No command publisher or mode switching.
#include <unitree/robot/channel/channel_subscriber.hpp>
#include "lowstate_stats.hpp"
#include <iostream>
#include <thread>
#include <mutex>
#include <net/if.h>

int main(int argc, char** argv) {
    if (argc != 2 || !if_nametoindex(argv[1])) return 2;
    using State = LowStateStats::State;
    using namespace unitree::robot;
    ChannelFactory::Instance()->Init(0, argv[1]);
    std::mutex mu;
    LowStateStats stats;
    ChannelSubscriber<State> sub("rt/lowstate");
    sub.InitChannel([&](const void* p){
        std::lock_guard<std::mutex> guard(mu);
        stats.add(*static_cast<const State*>(p), LowStateStats::Clock::now());
    });
    unsigned prev=0, gaps=0;
    LowStateStats snapshot;
    for (int i=0;i<10;++i) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        {
            std::lock_guard<std::mutex> guard(mu);
            snapshot = stats;
            snapshot.account_until(LowStateStats::Clock::now());
        }
        if (snapshot.count==prev) ++gaps;
        std::cout << "samples/s=" << snapshot.count-prev << " tick=" << snapshot.latest.tick() << " q:";
        if (snapshot.count) for (int j=0;j<12;++j) std::cout << " " << snapshot.latest.motor_state()[j].q();
        std::cout << std::endl;
        prev=snapshot.count;
    }
    snapshot.report(std::cout);
    std::cout << "gaps=" << gaps << " nonmonotonic=" << snapshot.nonmonotonic()
              << " invalid=" << snapshot.invalid << std::endl;
    return (gaps || snapshot.nonmonotonic() || snapshot.invalid) ? 1 : 0;
}
