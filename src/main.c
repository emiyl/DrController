#include "app.h"

#include <dsu/dsu_server.h>
#include <sdp_player.h>
#ifndef __SWITCH__
#include <SDL.h>
#include "../dependencies/sdp-player/src/network.h"
#include "../dependencies/sdp-player/src/media.h"
#include "../dependencies/sdp-player/src/profile.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int video_received;

static const char *stream_sdp_path(void)
{
#ifdef __SWITCH__
    return "sdmc:/switch/DrController/stream.sdp";
#else
    static char path[1024];
    static int initialized;
    if (!initialized) {
        char *pref_path = SDL_GetPrefPath("DrController", "DrController");
        if (pref_path) {
            snprintf(path, sizeof(path), "%sstream.sdp", pref_path);
            SDL_free(pref_path);
        } else {
            strcpy(path, "stream.sdp");
        }
        initialized = 1;
    }
    return path;
#endif
}

static bool write_stream_sdp(void)
{
    FILE *file = fopen(stream_sdp_path(), "wb");
    if (!file)
        return false;
    static const char sdp[] =
        "v=0\r\n"
        "o=- 0 0 IN IP4 0.0.0.0\r\n"
        "s=DrController Gamepad\r\n"
        "c=IN IP4 0.0.0.0\r\n"
        "t=0 0\r\n"
        "m=video 5004 RTP/AVP 96\r\n"
        "a=rtpmap:96 H264/90000\r\n"
        "a=fmtp:96 packetization-mode=1\r\n"
        "m=audio 5006 RTP/AVP 97\r\n"
        "a=rtpmap:97 opus/48000/2\r\n"
        "a=recvonly\r\n";
    bool ok = fwrite(sdp, 1, sizeof(sdp) - 1, file) == sizeof(sdp) - 1;
    fclose(file);
    return ok;
}

static void video_callback(void *userdata,
    const SdpPlayerVideoFrame *frame)
{
    DrControllerApp *app = userdata;
    video_received = 1;
    static unsigned callback_count;
#ifndef __SWITCH__
    static unsigned callback_last_count;
    static Uint32 callback_window_start;
#endif
    callback_count++;
#ifndef __SWITCH__
    uint32_t now = SDL_GetTicks();
#endif
#ifndef __SWITCH__
    if (!callback_window_start)
        callback_window_start = now;
#endif
    if (callback_count == 1 || callback_count % 100 == 0)
        fprintf(stderr,
                "DrController: video callback #%u: %dx%d "
                "plane0=%p plane1=%p plane2=%p\n",
                callback_count, frame->width, frame->height,
                (void *)frame->planes[0],
                (void *)frame->planes[1],
                (void *)frame->planes[2]);
#ifndef __SWITCH__
    if (callback_count - callback_last_count >= 30) {
        Uint32 elapsed = now - callback_window_start;
        if (elapsed > 0)
            fprintf(stderr,
                    "DrController: decoded video cadence: "
                    "callbacks=%u window_ms=%u fps=%.1f\n",
                    callback_count - callback_last_count,
                    elapsed,
                    (float)(callback_count - callback_last_count) *
                        1000.0f / (float)elapsed);
        callback_last_count = callback_count;
        callback_window_start = now;
    }
#endif
    drcontroller_app_render_video(app, frame);
}

int main(void)
{
    DrControllerApp *app = drcontroller_app_create();
    if (!app)
        return 1;
    if (!drcontroller_app_start_network(app)) {
        fprintf(stderr, "Could not initialize network services.\n");
        drcontroller_app_destroy(app);
        return 1;
    }

    DsuServerConfig config;
    if (!drcontroller_app_server_config(app, &config)) {
        drcontroller_app_stop_network(app);
        drcontroller_app_destroy(app);
        return 1;
    }
    DsuServer server = {0};
    if (!dsu_server_init(&server, &config)) {
        fprintf(stderr, "Could not bind DSU UDP port %d.\n", DSU_PORT);
        drcontroller_app_stop_network(app);
        drcontroller_app_destroy(app);
        return 1;
    }

    char message[128];
    if (strcmp(drcontroller_app_ip_address(app), "No network") == 0)
        snprintf(message, sizeof(message),
            "Device is not connected to a network");
    else
        snprintf(message, sizeof(message),
            "Listening on %s", drcontroller_app_ip_address(app));

    if (!write_stream_sdp())
        fprintf(stderr, "Could not write the SDP stream file: %s\n",
                stream_sdp_path());
#ifndef __SWITCH__
    Network network = {0};
    Media media = {0};
    Profile profile = {0};
    AVPacket *packet = av_packet_alloc();
    bool stream_started = false;
    if (network_open(&network, stream_sdp_path()) != 0 ||
        !packet ||
        profile_init(&profile, NULL) != 0 ||
        media_init(&media, network.format,
                   network.video_index,
                   network.audio_index,
                   1, 1) != 0 ||
        network_start(&network) != 0) {
        fprintf(stderr, "Could not open the direct SDP RTP stream.\n");
        if (packet)
            av_packet_free(&packet);
        packet = NULL;
    } else {
        media.profile = &profile;
        media.video_callback = video_callback;
        media.video_userdata = app;
        stream_started = true;
        fprintf(stderr, "DrController: direct SDP RTP player started\n");
    }
#else
    SdpPlayerOptions options = {
        .process_video = 1,
        .process_audio = 1,
        .profile_path = NULL,
    };
    SdpPlayer *player =
        sdp_player_open(stream_sdp_path(), &options);
    if (!player) {
        fprintf(stderr, "Could not open the SDP RTP stream: %s\n",
                stream_sdp_path());
    } else {
        sdp_player_set_video_callback(player, video_callback, app);
        fprintf(stderr, "DrController: SDP RTP player started\n");
    }
#endif

    DsuControllerState controller = {0};
    while (drcontroller_app_running(app)) {
        drcontroller_app_update_input(app, &controller);
        dsu_server_poll(&server, &controller);
        dsu_server_broadcast(&server, &controller);
        dsu_server_expire_clients(&server);
#ifndef __SWITCH__
        if (stream_started) {
            for (int i = 0; i < 4; ++i) {
                av_packet_unref(packet);
                if (!network_pop_packet(&network, packet))
                    break;
                enum AVMediaType type = AVMEDIA_TYPE_UNKNOWN;
                if (packet->stream_index == network.video_index)
                    type = AVMEDIA_TYPE_VIDEO;
                else if (packet->stream_index == network.audio_index)
                    type = AVMEDIA_TYPE_AUDIO;
                media_decode_packet(&media, packet, type, &profile);
            }
        }
#else
        if (player) {
            for (int i = 0; i < 4; ++i) {
                SdpPlayerFrame frame;
                if (!sdp_player_poll(player, &frame))
                    break;
            }
        }
#endif
        if (!video_received)
            drcontroller_app_render_message(app, message);
        drcontroller_app_sleep(app);
    }

#ifdef __SWITCH__
    if (player)
        sdp_player_close(player);
#else
    if (packet)
        av_packet_free(&packet);
    if (stream_started) {
        network_stop(&network);
        media_shutdown(&media);
        network_close(&network);
        profile_finish(&profile);
    }
#endif
    dsu_server_close(&server);
    drcontroller_app_stop_network(app);
    drcontroller_app_destroy(app);
    return 0;
}
