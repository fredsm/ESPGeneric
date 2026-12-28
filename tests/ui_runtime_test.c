#include <assert.h>
#include "eg_ui.h"
#include "eg_lifecycle.h"

static unsigned panel_starts,panel_stops,panel_writes,starts,stops;
static esp_err_t panel_start(void *ctx) { (void)ctx;++panel_starts;return ESP_OK; }
static esp_err_t panel_stop(void *ctx) { (void)ctx;++panel_stops;return ESP_OK; }
static esp_err_t panel_write(void *ctx,const eg_display_region_t *r,const void *p,size_t n)
{
    (void)ctx;(void)r;(void)p;(void)n;++panel_writes;return ESP_OK;
}
static esp_err_t lease(void *ctx,uint8_t owner) { (void)ctx;(void)owner;return ESP_OK; }
static esp_err_t tool_start(void *ctx,uint8_t owner,uint64_t now,const eg_tool_argument_t *a,
                           size_t count,eg_tool_next_t *next)
{
    (void)owner;(void)now;(void)a;(void)count;(void)next;++starts;
    assert(eg_ui_home(ctx)==ESP_ERR_INVALID_STATE); /* callback cannot mutate UI */
    return ESP_OK;
}
static esp_err_t step(void *ctx,uint8_t owner,uint64_t now,eg_tool_next_t *next)
{
    (void)ctx;(void)owner;(void)now;(void)next;return ESP_OK;
}
static esp_err_t tool_stop(void *ctx,uint8_t owner,eg_tool_exit_t reason)
{
    (void)ctx;(void)owner;(void)reason;++stops;return ESP_OK;
}
static const eg_tool_ops_t ops={.start=tool_start,.step=step,.stop=tool_stop};
static void grid_tests(void)
{
    const uint16_t size[][2]={{1,1},{5,3},{80,160},{128,64},{240,240},{410,502},
                               {480,800},{800,480},{1024,600},{65535,65535}};
    eg_ui_grid_t g;
    eg_display_region_t r;
    uint8_t index;
    assert(!eg_ui_grid_make(0,1,0,0,&g));
    assert(!eg_ui_grid_make(10,10,0,1,&g));
    assert(!eg_ui_grid_make(1,1,2,1,&g));
    assert(!eg_ui_grid_make(24,24,6,6,&g));
    assert(!eg_ui_grid_make(800,480,7,2,&g));
    for (unsigned i=0;i<sizeof(size)/sizeof(size[0]);++i) {
        for (unsigned c=0;c<=EG_UI_GRID_LIMIT;++c) for (unsigned h=0;h<=EG_UI_GRID_LIMIT;++h) {
            if (!eg_ui_grid_make(size[i][0],size[i][1],(uint8_t)c,(uint8_t)h,&g)) continue;
            unsigned cells=g.columns*g.rows;
            for (unsigned j=0;j<cells;++j) {
                assert(eg_ui_grid_cell(&g,(uint8_t)j,&r));
                assert(r.width && r.height && (uint32_t)r.x+r.width<=g.width && (uint32_t)r.y+r.height<=g.height);
                assert(eg_ui_grid_hit(&g,r.x,r.y,&index) && index==j);
                assert(eg_ui_grid_hit(&g,(uint16_t)(r.x+r.width-1),(uint16_t)(r.y+r.height-1),&index) && index==j);
                for (unsigned k=0;k<j;++k) {
                    eg_display_region_t q;
                    assert(eg_ui_grid_cell(&g,(uint8_t)k,&q));
                    assert((uint32_t)r.x+r.width<=q.x || (uint32_t)q.x+q.width<=r.x ||
                           (uint32_t)r.y+r.height<=q.y || (uint32_t)q.y+q.height<=r.y);
                }
            }
            assert(!eg_ui_grid_cell(&g,(uint8_t)cells,&r));
            assert(!eg_ui_grid_hit(&g,g.width,0,&index));
        }
    }
    assert(eg_ui_grid_make(800,480,0,0,&g) && g.columns==6 && g.rows==4);
    assert(!eg_ui_grid_hit(&g,0,0,&index));
    assert(eg_ui_grid_cell(&g,0,&r));
    assert(!eg_ui_grid_hit(&g,(uint16_t)(r.x+r.width),r.y,&index));
    assert(eg_ui_grid_make(80,160,0,0,&g) && g.columns==1 && g.rows==2);
    assert(eg_ui_grid_make(128,64,0,0,&g) && g.columns==1 && g.rows==1);
    assert(eg_ui_grid_make(410,502,4,4,&g));
    g.columns=UINT8_MAX;
    assert(!eg_ui_grid_hit(&g,10,10,&index));
    assert(!eg_ui_grid_cell(&g,0,&r));
}

static void runtime(bool provider)
{
    eg_ui_t ui={0};
    eg_tools_t tools={0};
    eg_tool_slot_t bg={0};
    eg_display_t display={0};
    eg_capabilities_t caps;
    eg_event_bus_t events;eg_events_init(&events);
    eg_tool_descriptor_t catalog[EG_TOOL_LIMIT];
    for (unsigned i=0;i<EG_TOOL_LIMIT;++i) catalog[i]=(eg_tool_descriptor_t){.id=(uint16_t)(i+1),.name="tool"};
    catalog[0].ops=&ops;catalog[0].context=&ui;
    catalog[1].ops=&ops;catalog[1].context=&ui;catalog[1].flags=EG_TOOL_BACKGROUND;
    const eg_tool_binding_t binding={.admit=lease,.retire=lease,.events=&events,.background=&bg,
        .foreground_owner=16,.background_owner=17};
    const eg_display_provider_t panel={.start=panel_start,.stop=panel_stop,.write=panel_write,
        .info={.width=800,.height=480,.format=EG_DISPLAY_RGB565}};
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_UI|EG_CAP_DISPLAY|EG_CAP_TOOLS));
    assert(eg_tools_init(&tools,catalog,EG_TOOL_LIMIT,&caps));
    assert(!eg_tools_bind(&tools,&binding));
    assert(!eg_display_init(&display,provider?&panel:NULL,&caps,&events));
    assert(!eg_ui_init(&ui,&tools,&display));
    assert(eg_ui_init(&ui,&tools,&display)==ESP_ERR_INVALID_STATE);
    eg_ui_status_t s;
    assert(!eg_ui_status(&ui,&s) && s.available==provider && !s.display_active);
    assert((bool)(caps.ready&EG_CAP_UI)==provider);
    uint32_t token=99;
    if (!provider) {
        assert(eg_ui_open(&ui,1)==ESP_ERR_INVALID_STATE);
        assert(eg_ui_launch(&ui,NULL,0,0,&token)==ESP_ERR_INVALID_STATE && !token);
        assert(!eg_ui_item(&ui,0) && !panel_starts && !panel_writes);
        /* The same headless tool still executes through the original API. */
        assert(!eg_tools_start(&tools,1,false,0) && starts==1);
        assert(!eg_tools_cancel(&tools,1) && stops==1);
        starts=stops=0;
        assert(!eg_ui_shutdown(&ui));assert(eg_tools_shutdown(&tools));assert(!eg_display_shutdown(&display));
        return;
    }
    assert(s.pages==3 && s.page==0 && !s.current);
    assert(eg_ui_item(&ui,0)->id==1 && eg_ui_item(&ui,23)->id==24 && !eg_ui_item(&ui,24));
    assert(!eg_ui_set_page(&ui,2) && eg_ui_item(&ui,15)->id==64 && !eg_ui_item(&ui,16));
    assert(eg_ui_set_page(&ui,3)==ESP_ERR_INVALID_ARG);
    assert(!eg_ui_set_grid(&ui,2,2));
    assert(!eg_ui_status(&ui,&s) && s.pages==16 && s.page==12 && eg_ui_item(&ui,0)->id==49);
    assert(eg_ui_set_grid(&ui,0,2)==ESP_ERR_INVALID_ARG);
    assert(!eg_ui_set_grid(&ui,0,0));
    assert(eg_ui_open(&ui,65)==ESP_ERR_NOT_FOUND);
    for (uint16_t id=1;id<=9;++id) assert(!eg_ui_open(&ui,id));
    assert(!eg_ui_status(&ui,&s) && s.current==9 && s.history_depth==6);
    assert(!eg_ui_open(&ui,9) && !eg_ui_status(&ui,&s) && s.history_depth==6);
    assert(!eg_ui_open(&ui,5) && !eg_ui_status(&ui,&s) && s.current==5 && s.history_depth==2);
    assert(!eg_ui_back(&ui) && !eg_ui_status(&ui,&s) && s.current==4);
    assert(!eg_ui_back(&ui) && !eg_ui_status(&ui,&s) && s.current==3);
    assert(!eg_ui_back(&ui) && !eg_ui_status(&ui,&s) && !s.current && s.page==2);
    assert(!eg_ui_back(&ui) && !eg_ui_open(&ui,1));
    assert(!eg_ui_item(&ui,0) && eg_ui_set_page(&ui,1)==ESP_ERR_INVALID_STATE);
    assert(eg_ui_launch(&ui,NULL,0,0,&token)==ESP_ERR_INVALID_STATE && !token && !starts);
    assert(!panel_starts && !panel_stops && !panel_writes);
    events.dispatching=true;
    assert(eg_ui_home(&ui)==ESP_ERR_INVALID_STATE && eg_ui_shutdown(&ui)==ESP_ERR_INVALID_STATE);
    events.dispatching=false;
    assert(!eg_display_start(&display));
    assert(!eg_ui_status(&ui,&s) && s.display_active);
    assert(!eg_ui_launch(&ui,NULL,0,0,&token) && token && starts==1);
    eg_tool_status_t run;
    assert(eg_ui_current_run(&ui,&run) && run.token==token && run.state==EG_TOOL_RUNNING);
    assert(!eg_ui_home(&ui) && !stops && !eg_ui_current_run(&ui,&run));
    assert(!eg_ui_open(&ui,3));
    uint32_t rejected=99;
    assert(eg_ui_launch(&ui,NULL,0,0,&rejected)==ESP_ERR_NOT_SUPPORTED && !rejected);
    assert(!eg_tools_start(&tools,2,true,0) && starts==2);
    assert(!eg_ui_open(&ui,1) && eg_ui_current_run(&ui,&run) && run.token==token);
    assert(!eg_display_stop(&display));
    assert(!eg_ui_status(&ui,&s) && !s.display_active && s.current==1);
    assert(!eg_ui_shutdown(&ui) && !(caps.ready&EG_CAP_UI));
    assert(eg_tools_query(&tools,token,&run) && run.state==EG_TOOL_RUNNING && !stops);
    assert(!eg_tools_cancel_run(&tools,token) && stops==1);
    assert(eg_tools_shutdown(&tools) && stops==2);
    assert(!eg_display_shutdown(&display) && panel_starts==1 && panel_stops==1 && !panel_writes);
}

/* Exercise the same dependency order and safe-boot flags as app_main,
 * with the empty production catalog and a configured but inactive panel. */
static eg_ui_t boot_ui;
static eg_tools_t boot_tools;
static eg_display_t boot_display;
static eg_capabilities_t boot_caps;
static const eg_display_provider_t boot_panel={.start=panel_start,.stop=panel_stop,.write=panel_write,
    .info={.width=128,.height=64,.format=EG_DISPLAY_MONO1}};
static const eg_tool_binding_t boot_binding={.admit=lease,.retire=lease,.foreground_owner=16,
    .background_owner=EG_RESOURCE_NO_OWNER};
static int32_t boot_display_init(void) { return eg_display_init(&boot_display,&boot_panel,&boot_caps,NULL); }
static int32_t boot_display_stop(void)
{
    assert(!boot_ui.initialized);
    return eg_display_shutdown(&boot_display);
}
static int32_t boot_tools_init(void)
{
    if (!eg_tools_init(&boot_tools,NULL,0,&boot_caps)) return ESP_FAIL;
    return eg_tools_bind(&boot_tools,&boot_binding);
}
static int32_t boot_tools_stop(void)
{
    assert(!boot_ui.initialized);
    return eg_tools_shutdown(&boot_tools) ? ESP_OK : ESP_FAIL;
}
static int32_t boot_ui_init(void) { return eg_ui_init(&boot_ui,&boot_tools,&boot_display); }
static int32_t boot_ui_stop(void) { return eg_ui_shutdown(&boot_ui); }
static void lifecycle_test(void)
{
    const eg_manager_t managers[]={
        {.id=0,.name="core",.flags=EG_MANAGER_REQUIRED},
        {.id=12,.name="display",.flags=EG_MANAGER_BOOT,.dependencies=EG_MANAGER_BIT(0),
         .init=boot_display_init,.stop=boot_display_stop},
        {.id=16,.name="tools",.flags=EG_MANAGER_BOOT,.dependencies=EG_MANAGER_BIT(0),
         .init=boot_tools_init,.stop=boot_tools_stop},
        {.id=18,.name="ui",.flags=EG_MANAGER_BOOT,.dependencies=EG_MANAGER_BIT(12)|EG_MANAGER_BIT(16),
         .init=boot_ui_init,.stop=boot_ui_stop}
    };
    eg_lifecycle_t lifecycle;
    assert(eg_capabilities_init(&boot_caps,0,0,EG_CAP_TOOLS|EG_CAP_DISPLAY|EG_CAP_UI));
    assert(eg_lifecycle_init(&lifecycle,managers,4,NULL));
    assert(eg_lifecycle_boot(&lifecycle,true)==EG_BOOT_SAFE && !boot_ui.initialized && !boot_caps.ready);
    assert(eg_lifecycle_shutdown(&lifecycle));
    assert(eg_lifecycle_init(&lifecycle,managers,4,NULL));
    assert(eg_lifecycle_boot(&lifecycle,false)==EG_BOOT_NORMAL && boot_ui.initialized);
    assert(boot_caps.ready==(EG_CAP_UI|EG_CAP_TOOLS));
    eg_ui_status_t status;
    assert(!eg_ui_status(&boot_ui,&status) && status.available && !status.display_active &&
           status.pages==1 && !eg_ui_item(&boot_ui,0));
    assert(!eg_ui_set_grid(&boot_ui,2,2) && !eg_ui_set_page(&boot_ui,0));
    assert(eg_lifecycle_shutdown(&lifecycle) && !boot_caps.ready && !boot_ui.initialized);
    assert(panel_starts==1 && panel_stops==1 && !panel_writes); /* boot never touches panel */
}

int main(void) { grid_tests();runtime(false);runtime(true);lifecycle_test();return 0; }
