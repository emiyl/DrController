#ifdef __SWITCH__
#include "app.h"
#include "display.h"

#include <switch.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MOTION_HANDLES 4
#define EXIT_HOLD_US 3000000ULL

struct DrControllerApp {
    DrControllerDisplay *display;
    PadState pad;
    HidSixAxisSensorHandle motion_handles[MOTION_HANDLES];
    char ip_address[INET_ADDRSTRLEN];
    DsuServerConfig config;
    bool nifm_initialized;
    bool socket_initialized;
};

static uint64_t clock_us(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000000ULL +
        (uint64_t)now.tv_nsec / 1000ULL;
}

static void initialize_motion(HidSixAxisSensorHandle handles[MOTION_HANDLES])
{
    if (R_SUCCEEDED(hidGetSixAxisSensorHandles(&handles[0], 1,
            HidNpadIdType_Handheld, HidNpadStyleTag_NpadHandheld)))
        hidStartSixAxisSensor(handles[0]);
    if (R_SUCCEEDED(hidGetSixAxisSensorHandles(&handles[1], 1,
            HidNpadIdType_No1, HidNpadStyleTag_NpadFullKey)))
        hidStartSixAxisSensor(handles[1]);
    if (R_SUCCEEDED(hidGetSixAxisSensorHandles(&handles[2], 2,
            HidNpadIdType_No1, HidNpadStyleTag_NpadJoyDual))) {
        hidStartSixAxisSensor(handles[2]);
        hidStartSixAxisSensor(handles[3]);
    }
}

DrControllerApp *drcontroller_app_create(void)
{
    DrControllerApp *app = calloc(1, sizeof(*app));
    if (!app)
        return NULL;
    if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        free(app);
        return NULL;
    }
    app->display = drcontroller_display_create();
    if (!app->display) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
        free(app);
        return NULL;
    }
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&app->pad);
    initialize_motion(app->motion_handles);
    strcpy(app->ip_address, "No network");
    return app;
}

void drcontroller_app_destroy(DrControllerApp *app)
{
    if (!app)
        return;
    for (unsigned i = 0; i < MOTION_HANDLES; ++i) {
        if (app->motion_handles[i].type_value != 0)
            hidStopSixAxisSensor(app->motion_handles[i]);
    }
    drcontroller_display_destroy(app->display);
    SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
    free(app);
}

bool drcontroller_app_start_network(DrControllerApp *app)
{
    app->nifm_initialized =
        R_SUCCEEDED(nifmInitialize(NifmServiceType_User));
    if (app->nifm_initialized) {
        uint32_t ip = 0;
        if (R_SUCCEEDED(nifmGetCurrentIpAddress(&ip))) {
            struct in_addr address = {.s_addr = ip};
            inet_ntop(AF_INET, &address, app->ip_address,
                sizeof(app->ip_address));
        }
    }
    app->socket_initialized =
        R_SUCCEEDED(socketInitializeDefault());
    return app->socket_initialized;
}

void drcontroller_app_stop_network(DrControllerApp *app)
{
    if (app->socket_initialized)
        socketExit();
    if (app->nifm_initialized)
        nifmExit();
}

bool drcontroller_app_server_config(DrControllerApp *app,
    DsuServerConfig *config)
{
    uint32_t id = (uint32_t)svcGetSystemTick();
    app->config = (DsuServerConfig){
        .server_id = id,
        .controller_mac = {0x02, 0x00, 0x44,
            (uint8_t)(id >> 16), (uint8_t)(id >> 8), (uint8_t)id},
    };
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
#ifdef NINTENDO_SWITCH2
    return "Nintendo Switch 2";
#else
    return "Nintendo Switch";
#endif
}

bool drcontroller_app_running(DrControllerApp *app)
{
    if (!appletMainLoop())
        return false;
    if (!drcontroller_display_process_events(app->display))
        return false;
    padUpdate(&app->pad);
    uint64_t buttons = padGetButtons(&app->pad);
    static uint64_t held_since = 0;
    bool both = (buttons &
        (HidNpadButton_Plus | HidNpadButton_Minus)) ==
        (HidNpadButton_Plus | HidNpadButton_Minus);
    uint64_t now = clock_us();
    if (!both)
        held_since = 0;
    else if (held_since == 0)
        held_since = now;
    else if (now - held_since >= EXIT_HOLD_US)
        return false;
    return true;
}

void drcontroller_app_update_input(DrControllerApp *app,
    DsuControllerState *state)
{
    memset(state, 0, sizeof(*state));
    state->connected = padIsConnected(&app->pad);
    uint64_t buttons = padGetButtons(&app->pad);
    const uint64_t switch_buttons[16] = {
        HidNpadButton_Left, HidNpadButton_Down, HidNpadButton_Right,
        HidNpadButton_Up, HidNpadButton_Plus, HidNpadButton_StickR,
        HidNpadButton_StickL, HidNpadButton_Minus,
        HidNpadButton_Y, HidNpadButton_B, HidNpadButton_A,
        HidNpadButton_X, HidNpadButton_R, HidNpadButton_L,
        HidNpadButton_ZR, HidNpadButton_ZL,
    };
    for (unsigned i = 0; i < 16; ++i) {
        if (!(buttons & switch_buttons[i]))
            continue;
        if (i < 8)
            state->button_masks[0] |= (uint8_t)(0x80U >> i);
        else
            state->button_masks[1] |= (uint8_t)(0x80U >> (i - 8));
    }

    HidAnalogStickState left = padGetStickPos(&app->pad, 0);
    HidAnalogStickState right = padGetStickPos(&app->pad, 1);
    state->left_stick_x =
        (uint8_t)((left.x + 32768) * 255 / 65535);
    state->left_stick_y =
        (uint8_t)((-left.y + 32768) * 255 / 65535);
    state->right_stick_x =
        (uint8_t)((right.x + 32768) * 255 / 65535);
    state->right_stick_y =
        (uint8_t)((-right.y + 32768) * 255 / 65535);
    state->analog_buttons[10] = (buttons & HidNpadButton_ZR) ? 255 : 0;
    state->analog_buttons[11] = (buttons & HidNpadButton_ZL) ? 255 : 0;

    HidSixAxisSensorHandle handle = {0};
    uint64_t style = padGetStyleSet(&app->pad);
    if (style & HidNpadStyleTag_NpadHandheld)
        handle = app->motion_handles[0];
    else if (style & HidNpadStyleTag_NpadFullKey)
        handle = app->motion_handles[1];
    else if (style & HidNpadStyleTag_NpadJoyDual)
        handle = app->motion_handles[2];
    HidSixAxisSensorState motion = {0};
    if (handle.type_value != 0 &&
        hidGetSixAxisSensorStates(handle, &motion, 1) > 0) {
        state->motion_valid = true;
        state->motion_timestamp_us = clock_us();
        state->acceleration[0] = motion.acceleration.x;
        state->acceleration[1] = motion.acceleration.y;
        state->acceleration[2] = motion.acceleration.z;
        state->angular_velocity[0] =
            motion.angular_velocity.x * (180.0f / 3.14159265358979323846f);
        state->angular_velocity[1] =
            motion.angular_velocity.y * (180.0f / 3.14159265358979323846f);
        state->angular_velocity[2] =
            motion.angular_velocity.z * (180.0f / 3.14159265358979323846f);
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
    svcSleepThread(10000000ULL);
}
#endif
