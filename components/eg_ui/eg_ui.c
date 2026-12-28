#include "eg_ui.h"

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_ui_t)<=32, "UI manager must remain compact");
#endif

/* Small displays do not waste pixels on margins. The adaptive grid targets
 * 80x64 logical pixels, capped at 4x4 normally, 6 columns on wide panels. */
static uint8_t padding(uint16_t w,uint16_t h)
{
    return w>=24 && h>=24 ? 4 : 0;
}
static uint8_t adaptive(uint16_t pixels,uint8_t pad,uint8_t minimum,uint8_t maximum)
{
    unsigned n=(pixels-pad)/(minimum+pad);
    return (uint8_t)(n==0 ? 1 : n>maximum ? maximum : n);
}

bool eg_ui_grid_make(uint16_t width,uint16_t height,uint8_t columns,uint8_t rows,eg_ui_grid_t *out)
{
    if (!out) return false;
    *out=(eg_ui_grid_t){0};
    if (!width || !height || ((columns==0)!=(rows==0)) ||
        columns>EG_UI_GRID_LIMIT || rows>EG_UI_GRID_LIMIT) return false;
    uint8_t pad=padding(width,height);
    if (!columns) {
        columns=adaptive(width,pad,80,width>=640 ? 6 : 4);
        rows=adaptive(height,pad,64,4);
    }
    if ((uint32_t)width<(uint32_t)columns+pad*(columns+1u) ||
        (uint32_t)height<(uint32_t)rows+pad*(rows+1u)) return false;
    *out=(eg_ui_grid_t){.width=width,.height=height,.columns=columns,.rows=rows};
    return true;
}

bool eg_ui_grid_cell(const eg_ui_grid_t *g,uint8_t index,eg_display_region_t *out)
{
    if (!out) return false;
    *out=(eg_display_region_t){0};
    eg_ui_grid_t valid;
    if (!g || !g->columns || !g->rows ||
        !eg_ui_grid_make(g->width,g->height,g->columns,g->rows,&valid) ||
        index>=g->columns*g->rows) return false;
    uint32_t pad=padding(g->width,g->height);
    uint32_t w=g->width-pad*(g->columns+1u);
    uint32_t h=g->height-pad*(g->rows+1u);
    uint32_t col=index%g->columns,row=index/g->columns;
    uint32_t left=w*col/g->columns,top=h*row/g->rows;
    *out=(eg_display_region_t){.x=(uint16_t)(left+pad*(col+1)),
        .y=(uint16_t)(top+pad*(row+1)),
        .width=(uint16_t)(w*(col+1)/g->columns-left),
        .height=(uint16_t)(h*(row+1)/g->rows-top)};
    return true;
}

bool eg_ui_grid_hit(const eg_ui_grid_t *g,uint16_t x,uint16_t y,uint8_t *index)
{
    if (!index) return false;
    *index=0;
    if (!g || x>=g->width || y>=g->height || !g->columns || !g->rows ||
        g->columns>EG_UI_GRID_LIMIT || g->rows>EG_UI_GRID_LIMIT) return false;
    for (uint8_t i=0;i<g->columns*g->rows;++i) {
        eg_display_region_t r;
        if (!eg_ui_grid_cell(g,i,&r)) return false;
        if (x>=r.x && y>=r.y && x-r.x<r.width && y-r.y<r.height) {
            *index=i; return true;
        }
    }
    return false;
}

static bool dispatching(const eg_event_bus_t *events) { return events && events->dispatching; }
static bool bound(const eg_ui_t *u)
{
    return u && u->initialized && u->tools->initialized && !u->tools->closing &&
        u->tools->binding && u->display->initialized &&
        (u->tools->capabilities->ready&EG_CAP_TOOLS);
}
static bool mutable(const eg_ui_t *u)
{
    return bound(u) && !u->tools->busy && !u->display->busy &&
        !dispatching(u->display->events) && !dispatching(u->tools->binding->events);
}
static bool available(const eg_ui_t *u)
{
    return bound(u) && u->display->provider && u->display->state!=EG_DISPLAY_STOPPED &&
        (u->tools->capabilities->ready&EG_CAP_UI);
}

esp_err_t eg_ui_init(eg_ui_t *u,eg_tools_t *tools,const eg_display_t *display)
{
    if (!u || !tools || !display) return ESP_ERR_INVALID_ARG;
    if (u->initialized || !tools->initialized || tools->closing || tools->busy ||
        !tools->binding || !display->initialized || display->busy ||
        display->state==EG_DISPLAY_STOPPED || display->caps!=tools->capabilities ||
        !(tools->capabilities->ready&EG_CAP_TOOLS) ||
        !(tools->capabilities->compiled&EG_CAP_UI) ||
        (tools->capabilities->ready&EG_CAP_UI) ||
        dispatching(display->events) || dispatching(tools->binding->events)) return ESP_ERR_INVALID_STATE;
    if (display->provider && !eg_capabilities_set_ready(tools->capabilities,EG_CAP_UI,true))
        return ESP_ERR_INVALID_STATE;
    *u=(eg_ui_t){.tools=tools,.display=display,.revision=1,.initialized=true};
    return ESP_OK;
}

esp_err_t eg_ui_shutdown(eg_ui_t *u)
{
    if (!u) return ESP_ERR_INVALID_ARG;
    if (!u->initialized) return ESP_OK;
    if (!mutable(u)) return ESP_ERR_INVALID_STATE;
    (void)eg_capabilities_set_ready(u->tools->capabilities,EG_CAP_UI,false);
    *u=(eg_ui_t){0};
    return ESP_OK;
}

static unsigned capacity(const eg_ui_grid_t *g) { return (unsigned)g->columns*g->rows; }

esp_err_t eg_ui_status(const eg_ui_t *u,eg_ui_status_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    *out=(eg_ui_status_t){0};
    if (!bound(u)) return ESP_ERR_INVALID_STATE;
    out->revision=u->revision;
    out->available=available(u);
    if (!out->available) return ESP_OK;
    const eg_display_info_t *info=&u->display->provider->info;
    if (!eg_ui_grid_make(info->width,info->height,u->columns,u->rows,&out->grid))
        return ESP_ERR_INVALID_STATE;
    unsigned cells=capacity(&out->grid);
    size_t count=eg_tools_count(u->tools);
    out->pages=(uint8_t)(count ? (count+cells-1)/cells : 1);
    out->page=u->page<out->pages ? u->page : 0;
    out->current=u->current;
    out->history_depth=u->depth;
    out->display_active=u->display->state==EG_DISPLAY_ACTIVE &&
        (u->tools->capabilities->ready&EG_CAP_DISPLAY);
    return ESP_OK;
}

esp_err_t eg_ui_set_grid(eg_ui_t *u,uint8_t columns,uint8_t rows)
{
    if (!mutable(u) || !available(u)) return ESP_ERR_INVALID_STATE;
    eg_ui_status_t s;
    eg_ui_grid_t next;
    if (eg_ui_status(u,&s)) return ESP_ERR_INVALID_STATE;
    if (!eg_ui_grid_make(s.grid.width,s.grid.height,columns,rows,&next)) return ESP_ERR_INVALID_ARG;
    /* Keep the first item of the previous page visible on the new grid. */
    unsigned anchor=s.page*capacity(&s.grid);
    if (u->columns!=columns || u->rows!=rows) ++u->revision;
    u->columns=columns; u->rows=rows;
    u->page=(uint8_t)(anchor/capacity(&next));
    return ESP_OK;
}

esp_err_t eg_ui_set_page(eg_ui_t *u,uint8_t page)
{
    if (!mutable(u) || !available(u) || u->current) return ESP_ERR_INVALID_STATE;
    eg_ui_status_t s;
    if (eg_ui_status(u,&s)) return ESP_ERR_INVALID_STATE;
    if (page>=s.pages) return ESP_ERR_INVALID_ARG;
    if (u->page!=page) ++u->revision;
    u->page=page;
    return ESP_OK;
}

const eg_tool_descriptor_t *eg_ui_item(const eg_ui_t *u,uint8_t cell)
{
    eg_ui_status_t s;
    if (eg_ui_status(u,&s) || !s.available || s.current || cell>=capacity(&s.grid)) return NULL;
    return eg_tools_at(u->tools,s.page*capacity(&s.grid)+cell);
}

esp_err_t eg_ui_open(eg_ui_t *u,uint16_t id)
{
    if (!mutable(u) || !available(u)) return ESP_ERR_INVALID_STATE;
    if (!id) return ESP_ERR_INVALID_ARG;
    if (!eg_tools_find(u->tools,id)) return ESP_ERR_NOT_FOUND;
    if (id==u->current) return ESP_OK;
    /* Existing route: pop to it. Otherwise push current (home is implicit);
     * a full stack drops only its oldest tool route. */
    for (uint8_t i=0;i<u->depth;++i) {
        if (u->history[i]==id) { u->depth=i; u->current=id; ++u->revision; return ESP_OK; }
    }
    if (u->current) {
        if (u->depth==EG_UI_HISTORY_LIMIT) {
            for (unsigned i=1;i<EG_UI_HISTORY_LIMIT;++i) u->history[i-1]=u->history[i];
            --u->depth;
        }
        u->history[u->depth++]=u->current;
    }
    u->current=id;++u->revision;
    return ESP_OK;
}

esp_err_t eg_ui_back(eg_ui_t *u)
{
    if (!mutable(u) || !available(u)) return ESP_ERR_INVALID_STATE;
    if (u->current) ++u->revision;
    u->current=u->depth ? u->history[--u->depth] : EG_TOOL_NONE;
    return ESP_OK;
}

esp_err_t eg_ui_home(eg_ui_t *u)
{
    if (!mutable(u) || !available(u)) return ESP_ERR_INVALID_STATE;
    if (u->current) ++u->revision;
    u->depth=0;u->current=EG_TOOL_NONE;
    return ESP_OK;
}

esp_err_t eg_ui_launch(eg_ui_t *u,const eg_tool_argument_t *arguments,uint8_t count,uint64_t now,uint32_t *token)
{
    if (!token) return ESP_ERR_INVALID_ARG;
    *token=0;
    if (!mutable(u) || !available(u) || !u->current ||
        u->display->state!=EG_DISPLAY_ACTIVE ||
        !(u->tools->capabilities->ready&EG_CAP_DISPLAY)) return ESP_ERR_INVALID_STATE;
    return eg_tools_invoke(u->tools,&(eg_tool_request_t){.id=u->current,.arguments=arguments,
        .argument_count=count},now,token);
}

bool eg_ui_current_run(const eg_ui_t *u,eg_tool_status_t *out)
{
    if (!out) return false;
    if (available(u) && u->current && eg_tools_status(u->tools,false,out) &&
        out->id==u->current && out->token) return true;
    *out=(eg_tool_status_t){.due_us=EG_TOOL_NO_DEADLINE,.owner=EG_RESOURCE_NO_OWNER};
    return false;
}
