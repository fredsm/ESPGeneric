/* Callisto desktop pattern: independent SDL viewport and device panel.
 * All pointer input, including the script runner, uses the firmware touch path. */
#include "runner.h"
#include "eg_gps.h"
#include <SDL.h>
#include <assert.h>
#include <stdio.h>
#include "eg_render.h"

static SDL_Renderer *controls;
static esp_err_t write_panel(void *ctx,const eg_display_region_t *box,const void *data,size_t len)
{
    (void)ctx;(void)len;
    const uint8_t *p=data;
    for(int y=0;y<box->height;y++)
        for(int x=0;x<box->width;x++,p+=3){
            SDL_SetRenderDrawColor(controls,p[0],p[1],p[2],255);
            SDL_RenderDrawPoint(controls,box->x+x,box->y+y);
        }
    return ESP_OK;
}
static void control_panel(void)
{
    static const char *const labels[]={"Battery","Charging","Brightness","Display","Wi-Fi","Bluetooth","GPS scene",
        "SD present","Pressure","Write fault","Keyboard","Masked","Action key","Home"};
    int values[]={device.battery,device.charging,device.value[SH_LIGHT],!shell.sleeping,device.value[SH_WIFI],
        device.value[SH_BT],device.value[SH_GPS],device.value[SH_SD],device.pressure};
    const eg_display_provider_t panel={.write=write_panel,.info={180,320,EG_DISPLAY_RGB888}};
    eg_display_t d={.provider=&panel,.initialized=true,.state=EG_DISPLAY_ACTIVE};
    SDL_SetRenderDrawColor(controls,8,17,28,255);SDL_RenderClear(controls);
    uint8_t bytes[160];
    for(unsigned i=0;i<14;i++){
        char text[30];
        static const char *const scenes[]={"Cold","Still","Drive","Tunnel","Offline","Bad CRC"};
        if(i==6)snprintf(text,sizeof(text),"GPS scene  %s",scenes[eg_gps.scenario]);
        else if(i<9)snprintf(text,sizeof(text),"%-13s %d",labels[i],values[i]);
        else snprintf(text,sizeof(text),"%s",labels[i]);
        SDL_Rect b={6,4+22*i,168,20};
        SDL_SetRenderDrawColor(controls,23,44,65,255);SDL_RenderFillRect(controls,&b);
        assert(!eg_render_text(&d,14,b.y+6,text,strlen(text),i<9?0x65edcd:0xfcfcff,0x172c41,bytes,sizeof(bytes)));
    }
    SDL_RenderPresent(controls);
}
void desktop(bool smoke)
{
    SDL_SetMainReady();
    assert(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_TIMER)==0);
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS,"0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS,"0");
    SDL_Rect area;SDL_GetDisplayUsableBounds(0,&area);
    if(smoke)area=(SDL_Rect){0,0,1400,1000};
    float ratio=shell.w==128?4.0f:1.0f;
    if(ratio*shell.h>area.h-100)ratio=(area.h-100)/(float)shell.h;
    int width=shell.w*ratio,height=shell.h*ratio;
    int x=area.x+(area.w-width-380)/2,y=area.y+50;
    int flags=smoke?SDL_WINDOW_HIDDEN:SDL_WINDOW_SHOWN;
    SDL_Window *win=SDL_CreateWindow("ESPGeneric | Synthetic display",x,y,width,height,flags|SDL_WINDOW_RESIZABLE);
    SDL_Window *side=SDL_CreateWindow("Device simulation",x+width+12,y,360,640,flags);
    assert(win && side);
    SDL_Renderer *render=SDL_CreateRenderer(win,-1,SDL_RENDERER_SOFTWARE);
    controls=SDL_CreateRenderer(side,-1,SDL_RENDERER_SOFTWARE);
    assert(render&&controls);
    SDL_RenderSetLogicalSize(render,shell.w,shell.h);
    SDL_RenderSetLogicalSize(controls,180,320);
    SDL_Texture *frame=SDL_CreateTexture(render,SDL_PIXELFORMAT_RGB565,SDL_TEXTUREACCESS_STREAMING,shell.w,shell.h);
    assert(frame);
    uint32_t last=SDL_GetTicks(),view=SDL_GetWindowID(win);
    bool quit=false,down=false,key=false,redraw=true;
    SDL_FingerID finger=0;
    do{
        SDL_Event e;
        uint32_t tick=SDL_GetTicks();
        advance(tick-last);last=tick;
        while(SDL_PollEvent(&e)){
            redraw=true;
            if(e.type==SDL_QUIT || (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_CLOSE))quit=true;
            if(e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST){
                cancel_contact();down=key=false;
            }
            if(e.type==SDL_KEYDOWN && !e.key.repeat){
                if(e.key.keysym.sym==SDLK_ESCAPE)eg_shell_home(&shell);
                if(e.key.keysym.sym==SDLK_SPACE){button(true);key=true;}
                if(e.key.keysym.sym==SDLK_F4)inject(3);
                if(e.key.keysym.sym==SDLK_F6)inject(12);
                if(e.key.keysym.sym==SDLK_F7)inject(13);
                if(e.key.keysym.sym==SDLK_F8)inject(14);
                if(e.key.keysym.sym==SDLK_F2)snapshot("preview.ppm");
            }
            if(e.type==SDL_KEYUP && e.key.keysym.sym==SDLK_SPACE && key){button(false);key=false;}
            if(e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT && !down){
                if(e.button.windowID==view){
                    int a=e.button.x,b=e.button.y;
                    if(a>=0&&a<shell.w&&b>=0&&b<shell.h){pointer(true,a,b);down=true;}
                }else if(e.button.y>=4){
                    int i=(e.button.y-4)/22;
                    if(i==12){button(true);key=true;}
                    else if(i==13)eg_shell_home(&shell);
                    else if(i<12)inject(i);
                }
            }
            if(e.type==SDL_MOUSEMOTION && down && e.motion.windowID==view)
                pointer(true,SDL_clamp(e.motion.x,0,shell.w-1),SDL_clamp(e.motion.y,0,shell.h-1));
            if(e.type==SDL_MOUSEBUTTONUP && e.button.button==SDL_BUTTON_LEFT){
                if(down){pointer(false,0,0);down=false;}
                if(key){button(false);key=false;}
            }
            if((e.type==SDL_FINGERDOWN||e.type==SDL_FINGERMOTION||e.type==SDL_FINGERUP)&&e.tfinger.windowID==view){
                if(e.type==SDL_FINGERDOWN && !down){finger=e.tfinger.fingerId;down=true;}
                if(down&&e.tfinger.fingerId==finger){
                    down=e.type!=SDL_FINGERUP;
                    pointer(down,SDL_clamp((int)(e.tfinger.x*shell.w),0,shell.w-1),
                            SDL_clamp((int)(e.tfinger.y*shell.h),0,shell.h-1));
                }
            }
        }
        redraw|=shell.dirty!=0;
        unsigned long long before=packets;
        paint();
        if(redraw || before!=packets){
            SDL_UpdateTexture(frame,NULL,pixels,2*shell.w);
            SDL_RenderClear(render);
            if(!shell.sleeping){
                uint8_t v=device.value[SH_LIGHT]*2+55;
                SDL_SetTextureColorMod(frame,v,v,v);
                SDL_RenderCopy(render,frame,NULL,NULL);
            }
            SDL_RenderPresent(render);
            control_panel();redraw=false;
        }
        SDL_Delay(12);
    }while(!quit&&!smoke);
    SDL_DestroyTexture(frame);SDL_DestroyRenderer(render);SDL_DestroyRenderer(controls);
    SDL_DestroyWindow(win);SDL_DestroyWindow(side);SDL_Quit();
}
