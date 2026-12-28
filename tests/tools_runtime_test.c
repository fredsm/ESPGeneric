#include <assert.h>
#include "eg_tools.h"
#include "eg_lifecycle.h"

static eg_tools_t tools;
static eg_capabilities_t caps;
static int32_t init(void) { return eg_tools_init(&tools,NULL,0,&caps) ? 0 : -1; }
static int32_t stop(void) { return eg_tools_shutdown(&tools) ? 0 : -1; }

static void lifecycle(void)
{
    eg_lifecycle_t r;
    const eg_manager_t managers[] = {
        {.name="core", .id=0, .flags=EG_MANAGER_REQUIRED},
        {.name="tools", .id=16, .flags=EG_MANAGER_BOOT, .dependencies=EG_MANAGER_BIT(0), .init=init, .stop=stop}
    };
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS));
    assert(eg_lifecycle_init(&r,managers,2,NULL));
    assert(eg_lifecycle_boot(&r,true)==EG_BOOT_SAFE && !tools.initialized && !caps.ready);
    assert(eg_lifecycle_shutdown(&r));
    assert(eg_lifecycle_init(&r,managers,2,NULL));
    assert(eg_lifecycle_boot(&r,false)==EG_BOOT_NORMAL && tools.initialized);
    assert(caps.ready==EG_CAP_TOOLS && eg_tools_count(&tools)==0);
    assert(eg_lifecycle_shutdown(&r) && !caps.ready && !tools.initialized);
}

int main(void)
{
    lifecycle();
    const eg_tool_descriptor_t catalog[] = {
        {.name="Info",.required=0,.id=1,.category=EG_TOOL_SYSTEM},
        {.name="Radio",.required=EG_CAP_WIFI,.id=2,.category=EG_TOOL_CONNECTIVITY},
        {.name="Bus",.required=EG_CAP_SPI,.id=3,.category=EG_TOOL_GENERAL},
        {.name="Files",.required=EG_CAP_STORAGE,.id=4,.category=EG_TOOL_STORAGE},
        {.name="Network",.required=EG_CAP_CONNECTIVITY,.id=5,.category=EG_TOOL_CONNECTIVITY},
        {.name="Display",.required=EG_CAP_DISPLAY,.id=6,.category=EG_TOOL_GENERAL}
    };
    eg_tools_t m={0}, duplicate={0};
    assert(eg_capabilities_init(&caps,EG_CAP_SPI,0,EG_CAP_TOOLS|EG_CAP_CONNECTIVITY));
    assert(!eg_tools_init(&m,NULL,1,&caps));
    assert(!eg_tools_init(&m,catalog,EG_TOOL_LIMIT+1,&caps));
    eg_tool_descriptor_t bad[2]={catalog[0],catalog[0]};
    assert(!eg_tools_init(&m,bad,2,&caps));
    bad[0].id=0;
    assert(!eg_tools_init(&m,bad,1,&caps));
    bad[0]=catalog[0];bad[0].required=UINT32_C(1)<<31;
    assert(!eg_tools_init(&m,bad,1,&caps));
    bad[0]=catalog[0];bad[0].category=EG_TOOL_CATEGORY_COUNT;
    assert(!eg_tools_init(&m,bad,1,&caps));
    bad[0]=catalog[0];bad[0].name="";
    assert(!eg_tools_init(&m,bad,1,&caps));
    assert(!caps.ready && !m.initialized);
    assert(eg_tools_init(&m,catalog,6,&caps));
    assert(!eg_tools_init(&duplicate,catalog,6,&caps));
    assert(!eg_tools_init(&m,catalog,6,&caps));
    assert(eg_tools_count(&m)==6 && eg_tools_at(&m,5)==&catalog[5] && !eg_tools_at(&m,6));
    assert(eg_tools_find(&m,4)==&catalog[3] && !eg_tools_find(&m,0));
    assert(eg_tools_availability(&m,999)==EG_TOOL_NOT_COMPILED);
    assert(eg_tools_availability(&m,1)==EG_TOOL_READY);
    assert(eg_tools_availability(&m,2)==EG_TOOL_UNSUPPORTED);
    assert(eg_tools_availability(&m,3)==EG_TOOL_NOT_CONFIGURED);
    assert(eg_tools_availability(&m,4)==EG_TOOL_MISSING_PROVIDER);
    assert(eg_tools_availability(&m,5)==EG_TOOL_INACTIVE);
    assert(eg_tools_availability(&m,6)==EG_TOOL_MISSING_PROVIDER);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_CONNECTIVITY,true));
    assert(eg_tools_availability(&m,5)==EG_TOOL_READY);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_CONNECTIVITY,false));
    assert(eg_tools_availability(&m,5)==EG_TOOL_INACTIVE);
    assert(eg_tools_shutdown(&m) && eg_tools_shutdown(&m));
    assert(!m.initialized && !eg_tools_count(&m) && !caps.ready);
    assert(eg_tools_availability(&m,1)==EG_TOOL_UNAVAILABLE);
    assert(eg_capabilities_init(&caps,0,0,0));
    assert(!eg_tools_init(&m,NULL,0,&caps));
    return 0;
}
