#include <cassert>
#include "eg_board.h"
#include "eg_platform.h"
#include "eg_system.h"
#include "eg_memory.h"
#include "eg_events.h"
#include "eg_lifecycle.h"
#include "eg_resources.h"
#include "eg_capabilities.h"
#include "eg_config.h"
#include "eg_console.h"
#include "eg_diagnostics.h"
#include "eg_diag_loopback.h"
#include "eg_power.h"
#include "eg_tools.h"
#include "eg_management.h"
extern "C" uint64_t eg_system_uptime_us(void){return 0;}

int main()
{
    eg_event_bus_t bus{};
    eg_events_init(&bus);
    eg_manager_t manager{};
    manager.name = "cpp-client";
    manager.flags = EG_MANAGER_REQUIRED;
    eg_lifecycle_t lifecycle{};
    assert(eg_lifecycle_init(&lifecycle, &manager, 1, &bus));
    assert(eg_lifecycle_boot(&lifecycle, false) == EG_BOOT_NORMAL);
    assert(eg_lifecycle_shutdown(&lifecycle));
    eg_resources_t resources{};
    eg_resources_init(&resources, nullptr);
    eg_capabilities_t caps{};
    assert(eg_capabilities_init(&caps, EG_CAP_SPI, 0, EG_CAP_POWER));
    eg_power_t power{};
    assert(!eg_power_init(&power,&caps,nullptr));
    assert(!eg_power_set_saving(&power,true));
    eg_power_status_t state{};
    assert(!eg_power_status(&power,&state)&&state.profile==EG_POWER_SAVING);
    assert(!eg_power_shutdown(&power));
    eg_tools_t tools{};
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS));
    assert(eg_tools_init(&tools,nullptr,0,&caps));
    assert(eg_tools_count(&tools)==0 && eg_tools_shutdown(&tools));
    eg_management_t management{};
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_MANAGEMENT));
    assert(eg_management_init(&management,nullptr,0,&caps,nullptr)==EG_MGMT_OK);
    assert(eg_management_quiescent(&management));
    assert(eg_management_shutdown(&management)==EG_MGMT_OK);
    uint8_t wire[EG_CONFIG_WIRE_SIZE]{};
    assert(eg_config_encode(eg_config_defaults(), wire));
    eg_console_parser_t parser{};
    assert(eg_console_feed(&parser, '\n') == EG_CONSOLE_NONE);
    return 0;
}
