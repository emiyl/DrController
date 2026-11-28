#include "display.h"
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunterminated-string-initialization"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunterminated-string-initialization"
#endif
#include "../dependencies/sdp-player/src/font.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

struct DrControllerDisplay {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *video_texture;
    bool running;
    SDL_FingerID finger_ids[2];
    bool finger_active[2];
    uint16_t touch_x[2];
    uint16_t touch_y[2];
};

static const struct Font *find_glyph(char ch)
{
    for (size_t i = 0; i < sizeof(font) / sizeof(font[0]); ++i) {
        if (font[i].letter == ch)
            return &font[i];
    }
    return NULL;
}

static int layout_text(SDL_Renderer *renderer, int x, int y,
    const char *text)
{
    const int scale = 3;
    int start_x = x;
    bool trailing_glyph = false;
    if (renderer)
        SDL_SetRenderDrawColor(renderer, 235, 240, 245, 255);
    for (size_t i = 0; text[i]; ++i) {
        char ch = (char)toupper((unsigned char)text[i]);
        if (ch == ' ') {
            x += 3 * scale;
            trailing_glyph = false;
            continue;
        }
        const struct Font *glyph = find_glyph(ch);
        if (!glyph)
            continue;
        int left = 5;
        int right = -1;
        for (int row = 0; row < 7; ++row) {
            for (int column = 0; column < 5; ++column) {
                if (glyph->code[row][column] == '#') {
                    if (column < left)
                        left = column;
                    if (column > right)
                        right = column;
                }
            }
        }
        if (right < left)
            continue;
        if (renderer) {
            for (int row = 0; row < 7; ++row) {
                for (int column = left; column <= right; ++column) {
                    if (glyph->code[row][column] != '#')
                        continue;
                    SDL_Rect pixel = {x + (column - left) * scale,
                        y + row * scale, scale, scale};
                    SDL_RenderFillRect(renderer, &pixel);
                }
            }
        }
        x += (right - left + 2) * scale;
        trailing_glyph = true;
    }
    return x - start_x - (trailing_glyph ? scale : 0);
}

DrControllerDisplay *drcontroller_display_create(void)
{
    DrControllerDisplay *display = calloc(1, sizeof(*display));
    if (!display)
        return NULL;
    display->running = true;
    display->window = SDL_CreateWindow("DrController",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        1280, 720, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!display->window) {
        free(display);
        return NULL;
    }
    display->renderer = SDL_CreateRenderer(display->window, -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!display->renderer)
        display->renderer = SDL_CreateRenderer(display->window, -1,
            SDL_RENDERER_SOFTWARE);
    if (!display->renderer) {
        SDL_DestroyWindow(display->window);
        free(display);
        return NULL;
    }
    return display;
}

void drcontroller_display_destroy(DrControllerDisplay *display)
{
    if (!display)
        return;
    if (display->video_texture)
        SDL_DestroyTexture(display->video_texture);
    SDL_DestroyRenderer(display->renderer);
    SDL_DestroyWindow(display->window);
    free(display);
}

void drcontroller_display_message(DrControllerDisplay *display,
    const char *message)
{
    if (!display)
        return;
    SDL_SetRenderDrawColor(display->renderer, 18, 24, 32, 255);
    SDL_RenderClear(display->renderer);
    int viewport_width = 1280;
    int viewport_height = 720;
    SDL_GetRendererOutputSize(display->renderer,
        &viewport_width, &viewport_height);
    int text_width = layout_text(NULL, 0, 0, message);
    layout_text(display->renderer,
        (viewport_width - text_width) / 2,
        (viewport_height - 21) / 2, message);
    SDL_RenderPresent(display->renderer);
}

void drcontroller_display_video(DrControllerDisplay *display,
    const SdpPlayerVideoFrame *frame)
{
    if (!display || !frame)
        return;
    if (!frame->planes[0] || !frame->planes[1] ||
        !frame->planes[2] || frame->width <= 0 || frame->height <= 0) {
        fprintf(stderr,
                "DrController: rejecting invalid YUV video frame "
                "%dx%d\n",
                frame->width, frame->height);
        return;
    }
    if (display->video_texture) {
        int width = 0;
        int height = 0;
        SDL_QueryTexture(display->video_texture, NULL, NULL, &width, &height);
        if (width != frame->width || height != frame->height) {
            SDL_DestroyTexture(display->video_texture);
            display->video_texture = NULL;
        }
    }
    if (!display->video_texture)
        display->video_texture = SDL_CreateTexture(display->renderer,
            SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING,
            frame->width, frame->height);
    if (!display->video_texture)
        return;
    if (SDL_UpdateYUVTexture(display->video_texture, NULL,
        frame->planes[0], frame->linesizes[0],
        frame->planes[1], frame->linesizes[1],
        frame->planes[2], frame->linesizes[2]) != 0) {
        fprintf(stderr, "DrController: SDL_UpdateYUVTexture failed: %s\n",
                SDL_GetError());
        return;
    }
    SDL_RenderClear(display->renderer);
    if (SDL_RenderCopy(display->renderer,
                       display->video_texture, NULL, NULL) != 0)
        fprintf(stderr,
                "DrController: SDL_RenderCopy failed: %s\n",
                SDL_GetError());
    SDL_RenderPresent(display->renderer);
    static unsigned display_update_count;
    display_update_count++;
    if (display_update_count == 1 ||
        display_update_count % 100 == 0)
        fprintf(stderr,
                "DrController: SDL YUV update #%u: %dx%d "
                "texture_size=%dx%d\n",
                display_update_count, frame->width, frame->height,
                frame->width, frame->height);
}

bool drcontroller_display_process_events(DrControllerDisplay *display)
{
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT)
            display->running = false;
        else if (event.type == SDL_FINGERDOWN ||
                 event.type == SDL_FINGERUP ||
                 event.type == SDL_FINGERMOTION) {
            unsigned slot = 2;
            for (unsigned i = 0; i < 2; ++i) {
                if (display->finger_active[i] &&
                    display->finger_ids[i] == event.tfinger.fingerId)
                    slot = i;
            }
            if (event.type == SDL_FINGERDOWN && slot == 2) {
                for (unsigned i = 0; i < 2; ++i) {
                    if (!display->finger_active[i]) {
                        slot = i;
                        break;
                    }
                }
            }
            if (slot < 2) {
                if (event.type == SDL_FINGERUP)
                    display->finger_active[slot] = false;
                else {
                    display->finger_active[slot] = true;
                    display->finger_ids[slot] = event.tfinger.fingerId;
                    display->touch_x[slot] =
                        (uint16_t)(event.tfinger.x * 65535.0f);
                    display->touch_y[slot] =
                        (uint16_t)(event.tfinger.y * 65535.0f);
                }
            }
        }
    }
    return display->running;
}

void drcontroller_display_touch(const DrControllerDisplay *display,
    unsigned index, bool *active, uint8_t *id,
    uint16_t *x, uint16_t *y)
{
    if (!display || index >= 2)
        return;
    *active = display->finger_active[index];
    *id = (uint8_t)(display->finger_ids[index] & 0xff);
    *x = display->touch_x[index];
    *y = display->touch_y[index];
}
