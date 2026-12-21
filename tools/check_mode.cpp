#include <unitree/robot/b2/motion_switcher/motion_switcher_client.hpp>
#include <unitree/robot/channel/channel_factory.hpp>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <unistd.h>

using unitree::robot::b2::MotionSwitcherClient;

std::string check_mode(MotionSwitcherClient& client) {
    std::string form, name;
    const auto result = client.CheckMode(form, name);
    if (result != 0) {
        throw std::runtime_error("CheckMode failed, code=" + std::to_string(result));
    }
    std::cout << "CheckMode OK form=\"" << form << "\" name=\"" << name << "\"\n";
    return name;
}

int main(int argc, char** argv) {
    const bool release = argc == 3 && std::string(argv[2]) == "--release";
    if (argc != 2 && !release) return 2;
    if (release && !isatty(STDIN_FILENO)) {
        std::cerr << "Release requires an interactive terminal.\n";
        return 2;
    }
    try {
        unitree::robot::ChannelFactory::Instance()->Init(0, argv[1]);
        MotionSwitcherClient client;
        client.SetTimeout(3.0f);
        client.Init();
        const auto current = check_mode(client);
        if (!release || current.empty()) return 0;

        const std::string expected = std::string("RELEASE-") + argv[1];
        std::cout << "Robot may lose support. Secure it before releasing " << current
                  << ". Type " << expected << " to confirm: ";
        std::string answer;
        if (!std::getline(std::cin, answer) || answer != expected) {
            std::cerr << "Release cancelled.\n";
            return 2;
        }
        if (check_mode(client) != current) {
            std::cerr << "Mode changed during confirmation. Release cancelled.\n";
            return 1;
        }
        const auto result = client.ReleaseMode();
        std::cout << "ReleaseMode code=" << result << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(3));
        const auto remaining = check_mode(client);
        if (result != 0 || !remaining.empty()) return 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
