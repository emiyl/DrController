#pragma once

#include <SDL.h>
#include <stdbool.h>
#include <sdp_player.h>

typedef struct DrControllerDisplay DrControllerDisplay;

DrControllerDisplay *drcontroller_display_create(void);
void drcontroller_display_destroy(DrControllerDisplay *display);
bool drcontroller_display_process_events(DrControllerDisplay *display);
void drcontroller_display_touch(const DrControllerDisplay *display,
    unsigned index, bool *active, uint8_t *id,
    uint16_t *x, uint16_t *y);
void drcontroller_display_message(DrControllerDisplay *display,
    const char *message);
void drcontroller_display_video(DrControllerDisplay *display,
    const SdpPlayerVideoFrame *frame);
