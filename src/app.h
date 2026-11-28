#pragma once

#include <stdbool.h>
#include <dsu/dsu_server.h>
#include <sdp_player.h>

typedef struct DrControllerApp DrControllerApp;

DrControllerApp *drcontroller_app_create(void);
void drcontroller_app_destroy(DrControllerApp *app);
bool drcontroller_app_running(DrControllerApp *app);
bool drcontroller_app_start_network(DrControllerApp *app);
void drcontroller_app_stop_network(DrControllerApp *app);
bool drcontroller_app_server_config(DrControllerApp *app,
    DsuServerConfig *config);
const char *drcontroller_app_ip_address(const DrControllerApp *app);
const char *drcontroller_app_name(const DrControllerApp *app);
void drcontroller_app_update_input(DrControllerApp *app,
    DsuControllerState *state);
void drcontroller_app_render_message(DrControllerApp *app,
    const char *message);
void drcontroller_app_render_video(DrControllerApp *app,
    const SdpPlayerVideoFrame *frame);
void drcontroller_app_sleep(DrControllerApp *app);
