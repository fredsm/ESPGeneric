#pragma once
#include "eg_shell.h"
extern eg_shell_t shell;
extern eg_shell_services_t device;
extern uint16_t *pixels;
extern unsigned long long transferred,packets;
extern unsigned psram;
void advance(unsigned ms);
void paint(void);
void cancel_contact(void);
void pointer(bool down,int x,int y);
void button(bool down);
void inject(unsigned control);
void demo_editor(bool masked);
void snapshot(const char *path);
void desktop(bool smoke);
#ifdef EG_COMPARE
void candidate_start(void);
void candidate_draw(eg_display_t *);
void candidate_stop(void);
#endif

bool panel_running(void);
void panel_poll(void);
void panel_local(unsigned);
void panel_label(char *,size_t);
bool panel_qr(uint8_t *,size_t);
