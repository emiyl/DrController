#ifndef __SWITCH__
#include "app.h"
#include "display.h"

#include <SDL.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct DrControllerApp {
    DrControllerDisplay *display;
    SDL_GameController *controller;
    char ip_address[INET_ADDRSTRLEN];
    DsuServerConfig config;
    bool running;
};

static bool find_local_ipv4(char *output, size_t size)
{
    struct ifaddrs *interfaces = NULL;
    if (getifaddrs(&interfaces) != 0)
        return false;
    for (struct ifaddrs *entry = interfaces; entry; entry = entry->ifa_next) {
        if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET ||
            (entry->ifa_flags & IFF_LOOPBACK) ||
            !(entry->ifa_flags & IFF_UP))
            continue;
        struct sockaddr_in *address =
            (struct sockaddr_in *)entry->ifa_addr;
        if (address->sin_addr.s_addr == 0)
            continue;
        if (inet_ntop(AF_INET, &address->sin_addr, output, size)) {
            freeifaddrs(interfaces);
            return true;
        }
    }
    freeifaddrs(interfaces);
    return false;
}

DrControllerApp *drcontroller_app_create(void)
{
    DrControllerApp *app = calloc(1, sizeof(*app));
    if (!app)
        return NULL;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO |
                 SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) != 0) {
        free(app);
        return NULL;
    }
    app->display = drcontroller_display_create();
    if (!app->display) {
        SDL_Quit();
        free(app);
        return NULL;
    }
    strcpy(app->ip_address, "No network");
    find_local_ipv4(app->ip_address, sizeof(app->ip_address));
    app->running = true;
    uint32_t id = (uint32_t)(SDL_GetPerformanceCounter() ^ (uint64_t)time(NULL));
    app->config = (DsuServerConfig){
        .server_id = id,
        .controller_mac = {0x02, 0x44, 0x53,
            (uint8_t)(id >> 16), (uint8_t)(id >> 8), (uint8_t)id},
    };
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) {
            app->controller = SDL_GameControllerOpen(i);
            if (app->controller)
                break;
        }
    }
    return app;
}

void drcontroller_app_destroy(DrControllerApp *app)
{
    if (!app)
        return;
    if (app->controller)
        SDL_GameControllerClose(app->controller);
    drcontroller_display_destroy(app->display);
    SDL_Quit();
    free(app);
}

bool drcontroller_app_start_network(DrControllerApp *app)
{
    return app != NULL;
}

void drcontroller_app_stop_network(DrControllerApp *app)
{
    (void)app;
}

bool drcontroller_app_server_config(DrControllerApp *app,
    DsuServerConfig *config)
{
    if (!app || !config)
        return false;
    *config = app->config;
    return true;
}

const char *drcontroller_app_ip_address(const DrControllerApp *app)
{
    return app->ip_address;
}

const char *drcontroller_app_name(const DrControllerApp *app)
{
    (void)app;
    return "Desktop SDL";
}

bool drcontroller_app_running(DrControllerApp *app)
{
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT)
            app->running = false;
        else if (event.type == SDL_CONTROLLERDEVICEADDED &&
                 !app->controller)
            app->controller =
                SDL_GameControllerOpen(event.cdevice.which);
        else if (event.type == SDL_CONTROLLERDEVICEREMOVED &&
                 app->controller &&
                 event.cdevice.which ==
                     SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(
                         app->controller))) {
            SDL_GameControllerClose(app->controller);
            app->controller = NULL;
        }
        else if (event.type == SDL_KEYDOWN &&
                 event.key.keysym.sym == SDLK_ESCAPE)
            app->running = false;
    }
    if (!drcontroller_display_process_events(app->display))
        app->running = false;
    return app->running;
}

void drcontroller_app_update_input(DrControllerApp *app,
    DsuControllerState *state)
{
    SDL_GameControllerUpdate();
    memset(state, 0, sizeof(*state));
    state->connected = app->controller != NULL;
    if (app->controller) {
        if (SDL_GameControllerGetButton(app->controller,
                SDL_CONTROLLER_BUTTON_DPAD_LEFT))
            state->button_masks[0] |= 0x80;
        if (SDL_GameControllerGetButton(app->controller,
                SDL_CONTROLLER_BUTTON_DPAD_DOWN))
            state->button_masks[0] |= 0x40;
        if (SDL_GameControllerGetButton(app->controller,
                SDL_CONTROLLER_BUTTON_DPAD_RIGHT))
            state->button_masks[0] |= 0x20;
        if (SDL_GameControllerGetButton(app->controller,
                SDL_CONTROLLER_BUTTON_DPAD_UP))
            state->button_masks[0] |= 0x10;
        if (SDL_GameControllerGetButton(app->controller,
                SDL_CONTROLLER_BUTTON_A))
            state->button_masks[1] |= 0x20;
        if (SDL_GameControllerGetButton(app->controller,
                SDL_CONTROLLER_BUTTON_B))
            state->button_masks[1] |= 0x40;
        if (SDL_GameControllerGetButton(app->controller,
                SDL_CONTROLLER_BUTTON_X))
            state->button_masks[1] |= 0x08;
        if (SDL_GameControllerGetButton(app->controller,
                SDL_CONTROLLER_BUTTON_Y))
            state->button_masks[1] |= 0x10;
        state->left_stick_x =
            (uint8_t)((SDL_GameControllerGetAxis(app->controller,
                SDL_CONTROLLER_AXIS_LEFTX) + 32768) * 255 / 65535);
        state->left_stick_y =
            (uint8_t)((-SDL_GameControllerGetAxis(app->controller,
                SDL_CONTROLLER_AXIS_LEFTY) + 32768) * 255 / 65535);
        state->right_stick_x =
            (uint8_t)((SDL_GameControllerGetAxis(app->controller,
                SDL_CONTROLLER_AXIS_RIGHTX) + 32768) * 255 / 65535);
        state->right_stick_y =
            (uint8_t)((-SDL_GameControllerGetAxis(app->controller,
                SDL_CONTROLLER_AXIS_RIGHTY) + 32768) * 255 / 65535);
    }
    for (unsigned i = 0; i < 2; ++i)
        drcontroller_display_touch(app->display, i,
            &state->touches[i].active, &state->touches[i].id,
            &state->touches[i].x, &state->touches[i].y);
    state->touch_button =
        state->touches[0].active || state->touches[1].active;
}

void drcontroller_app_render_message(DrControllerApp *app,
    const char *message)
{
    drcontroller_display_message(app->display, message);
}

void drcontroller_app_render_video(DrControllerApp *app,
    const SdpPlayerVideoFrame *frame)
{
    drcontroller_display_video(app->display, frame);
}

void drcontroller_app_sleep(DrControllerApp *app)
{
    (void)app;
    SDL_Delay(8);
}
#endif
