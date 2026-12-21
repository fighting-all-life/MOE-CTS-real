#include "FSM/CtrlFSM.h"
#include "FSM/State_Passive.h"
#include "FSM/State_FixStand.h"
#include "FSM/State_RLBase.h"

std::unique_ptr<LowCmd_t> FSMState::lowcmd = nullptr;
std::shared_ptr<LowState_t> FSMState::lowstate = nullptr;
std::shared_ptr<SportModeState_t> FSMState::sportmodestate = nullptr;
std::shared_ptr<Keyboard> FSMState::keyboard = nullptr;

void init_fsm_state()
{
    auto lowcmd_sub = std::make_shared<unitree::robot::go2::subscription::LowCmd>();
    usleep(0.2 * 1e6);
    if(!lowcmd_sub->isTimeout())
    {
        spdlog::critical("The other process is using the lowcmd channel, please close it first.");
        std::exit(EXIT_FAILURE);
    }
    FSMState::lowcmd = std::make_unique<LowCmd_t>();
    FSMState::lowstate = std::make_shared<LowState_t>();
    FSMState::sportmodestate = std::make_shared<SportModeState_t>();
    spdlog::info("Waiting for connection to robot...");
    FSMState::lowstate->wait_for_connection();
    spdlog::info("Connected to robot.");
}

int main(int argc, char** argv)
{
    // Load parameters
    auto vm = param::helper(argc, argv);
    auto iface = vm["network"].as<std::string>();
    if (iface.empty() || iface == "lo" || !std::getenv("GO2_CONFIRMED_IFACE") ||
        iface != std::getenv("GO2_CONFIRMED_IFACE")) {
        std::cerr << "Use the interactive real.sh launcher with an explicit interface.\n";
        return EXIT_FAILURE;
    }

    std::cout << " --- Unitree Robotics --- \n";
    std::cout << "     Go2 Controller \n";

    // Unitree DDS Config
    unitree::robot::ChannelFactory::Instance()->Init(0, vm["network"].as<std::string>());

    init_fsm_state();

    // Initialize FSM
    auto & joy = FSMState::lowstate->joystick;
    auto fsm = std::make_unique<CtrlFSM>(new State_Passive(FSMMode::Passive));
    auto* stand = new State_FixStand(FSMMode::FixStand);
    auto* crouch = new State_FixStand(FSMMode::Crouch);
    auto toggle = [&joy] { return joy.LT.pressed && joy.A.on_pressed; };
    fsm->states.back()->registered_checks.emplace_back(toggle, FSMMode::FixStand);
    stand->registered_checks.emplace_back([stand, toggle] {
        return stand->complete() && toggle();
    }, FSMMode::Crouch);
    crouch->registered_checks.emplace_back([crouch, toggle] {
        return crouch->complete() && toggle();
    }, FSMMode::FixStand);
    fsm->add(stand);
    fsm->add(crouch);

    // Helper lambda to check if a policy is configured (not null)
    auto check_policy_valid = [](std::string policy_key) -> bool {
        auto cfg = param::config["FSM"]["Velocity"];
        if (!cfg[policy_key] || cfg[policy_key].IsNull()) {
            return false;
        }
        return true;
    };

// Helper lambda to register velocity transitions
    auto register_velocity_transitions = [&](BaseState* state) {
        auto ready = [state, stand] { return state != stand || stand->complete(); };
        // Start + Up -> Velocity_Up
        state->registered_checks.emplace_back(
            std::make_pair(
                [&joy, ready, check_policy_valid]()->bool{ 
                    return ready() && joy.start.on_pressed && joy.up.pressed && check_policy_valid("policy_dir_up"); 
                }, 
                FSMMode::Velocity_Up
            )
        );
        // Start + Down -> Velocity_Down
        state->registered_checks.emplace_back(
            std::make_pair(
                [&joy, ready, check_policy_valid]()->bool{ 
                    return ready() && joy.start.on_pressed && joy.down.pressed && check_policy_valid("policy_dir_down"); 
                }, 
                FSMMode::Velocity_Down
            )
        );
        // Start + Left -> Velocity_Left
        state->registered_checks.emplace_back(
            std::make_pair(
                [&joy, ready, check_policy_valid]()->bool{ 
                    return ready() && joy.start.on_pressed && joy.left.pressed && check_policy_valid("policy_dir_left"); 
                }, 
                FSMMode::Velocity_Left
            )
        );
        // Start + Right -> Velocity_Right
        state->registered_checks.emplace_back(
            std::make_pair(
                [&joy, ready, check_policy_valid]()->bool{ 
                    return ready() && joy.start.on_pressed && joy.right.pressed && check_policy_valid("policy_dir_right"); 
                }, 
                FSMMode::Velocity_Right
            )
        );
    };

    // Register transitions for FixStand
    register_velocity_transitions(stand);

    // Add RL states and register transitions for them as well
    std::vector<State_RLBase*> rl_states;
    rl_states.push_back(new State_RLBase(FSMMode::Velocity_Up, "Velocity_Up", "policy_dir_up", "Velocity"));
    rl_states.push_back(new State_RLBase(FSMMode::Velocity_Down, "Velocity_Down", "policy_dir_down", "Velocity"));
    rl_states.push_back(new State_RLBase(FSMMode::Velocity_Left, "Velocity_Left", "policy_dir_left", "Velocity"));
    rl_states.push_back(new State_RLBase(FSMMode::Velocity_Right, "Velocity_Right", "policy_dir_right", "Velocity"));

    for(auto state : rl_states) {
        state->registered_checks.emplace_back([&joy, toggle] {
            return toggle() && std::abs(joy.lx()) < 0.05f &&
                   std::abs(joy.ly()) < 0.05f && std::abs(joy.rx()) < 0.05f;
        }, FSMMode::Crouch);
        register_velocity_transitions(state);
        fsm->add(state);
    }

    fsm->start();
    std::cout << "L2+A: stand / crouch and hold. Center sticks before exiting a policy.\n"
              << "L2+B: Passive damping. Up+Start: 31K. Down+Start: 75K." << std::endl;

    while (true)
    {
        sleep(1);
    }
    
    return 0;
}

