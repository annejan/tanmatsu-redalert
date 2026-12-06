// SPDX-FileCopyrightText: 2020 Electronic Arts Inc.
// SPDX-FileCopyrightText: Vanilla Conquer contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later AND LicenseRef-EA-GPL-Section-7
//
// Video backend for the Tanmatsu, in place of upstream's common/video_sdl2.cpp.
//
// The engine draws 8-bit palettised surfaces. The visible one is turned into
// RGB565 with the current palette, the mouse cursor is drawn on top (the
// engine relies on the backend for that, like SDL2's software cursor), and
// display.c scales and rotates the result onto the panel on the other core.

#include "crashlog.h"
#include "display.h"
#include "vc_tanmatsu.h"

#include "gbuffer.h"
#include "palette.h"
#include "settings.h"
#include "video.h"
#include "wwmouse.h"

#include "esp_heap_caps.h"
#include "esp_log.h"

#include <cstring>

static const char TAG[] = "video";

static uint16_t palette565[256];

static uint16_t* pictures[2] = {nullptr, nullptr};
static int picture_index = 0;
static int game_w = 0;
static int game_h = 0;

static struct
{
    float X;
    float Y;
    const uint8_t* Raw;
    int W;
    int H;
    int HotX;
    int HotY;
} cursor;

/*
** Surface monitor (nothing to restore on this platform)
*/

class SurfaceMonitorClassTanmatsu : public SurfaceMonitorClass
{
public:
    virtual void Restore_Surfaces()
    {
    }
    virtual void Set_Surface_Focus(bool in_focus)
    {
    }
    virtual void Release()
    {
    }
};

static SurfaceMonitorClassTanmatsu AllSurfacesTanmatsu;
SurfaceMonitorClass& AllSurfaces = AllSurfacesTanmatsu;

SurfaceMonitorClass::SurfaceMonitorClass()
{
    SurfacesRestored = false;
}

/*
** Mode setting
*/

bool Set_Video_Mode(int w, int h, int bits_per_pixel)
{
    if (bits_per_pixel != 8) {
        ESP_LOGE(TAG, "Only 8-bit video modes are supported, not %d", bits_per_pixel);
        return false;
    }

    if (pictures[0] == nullptr || game_w != w || game_h != h) {
        display_present_wait();
        for (auto& picture : pictures) {
            heap_caps_free(picture);
            picture = display_alloc_buffer(w, h);
            if (picture == nullptr) {
                ESP_LOGE(TAG, "No memory for a %dx%d picture", w, h);
                return false;
            }
        }
    }

    esp_err_t res = (game_w == 0) ? display_init(w, h) : display_set_picture_size(w, h);
    if (res != ESP_OK) {
        return false;
    }

    game_w = w;
    game_h = h;
    cursor.X = w / 2;
    cursor.Y = h / 2;
    ESP_LOGI(TAG, "Video mode %dx%d", w, h);
    return true;
}

void Reset_Video_Mode()
{
    display_present_wait();
}

void Toggle_Video_Fullscreen()
{
}

void Get_Video_Scale(float& x, float& y)
{
    x = 1.0f;
    y = 1.0f;
}

void Set_Video_Cursor_Clip(bool clipped)
{
}

unsigned Get_Free_Video_Memory()
{
    return 1000000000;
}

unsigned Get_Video_Hardware_Capabilities()
{
    return VIDEO_BLITTER;
}

void Wait_Vert_Blank()
{
}

void Wait_Blit()
{
}

/*
** Mouse position. The engine reads it in game pixels; the input code moves
** it by relative amounts (USB mouse or the keyboard's cursor keys).
*/

void Move_Video_Mouse(float xrel, float yrel)
{
    float sensitivity = Settings.Mouse.Sensitivity / 100.0f;
    cursor.X += xrel * sensitivity;
    cursor.Y += yrel * sensitivity;

    if (cursor.X >= game_w) {
        cursor.X = game_w - 1;
    } else if (cursor.X < 0) {
        cursor.X = 0;
    }
    if (cursor.Y >= game_h) {
        cursor.Y = game_h - 1;
    } else if (cursor.Y < 0) {
        cursor.Y = 0;
    }
}

void Get_Video_Mouse(int& x, int& y)
{
    x = (int)cursor.X;
    y = (int)cursor.Y;
}

void Set_Video_Cursor(void* image, int w, int h, int hotx, int hoty)
{
    cursor.Raw = (const uint8_t*)image;
    cursor.W = w;
    cursor.H = h;
    cursor.HotX = hotx;
    cursor.HotY = hoty;
}

/*
** Palette: 256 entries of 6-bit VGA red, green, blue.
*/

void Set_DD_Palette(void* rpalette)
{
    const uint8_t* rgb = (const uint8_t*)rpalette;

    static unsigned calls = 0;
    if (calls < 5 || calls % 100 == 0) {
        unsigned sum = 0;
        for (int i = 0; i < 768; i++) {
            sum += rgb[i] & 0x3F;
        }
        ESP_LOGI(TAG, "Palette #%u, brightness sum %u", calls, sum);
    }
    calls++;

    for (int i = 0; i < 256; i++) {
        unsigned r = rgb[i * 3] & 0x3F;
        unsigned g = rgb[i * 3 + 1] & 0x3F;
        unsigned b = rgb[i * 3 + 2] & 0x3F;
        palette565[i] = (uint16_t)(((r >> 1) << 11) | (g << 5) | (b >> 1));
    }
}

/*
** Surfaces
*/

class VideoSurfaceTanmatsu;
static VideoSurfaceTanmatsu* frontSurface = nullptr;

class VideoSurfaceTanmatsu : public VideoSurface
{
public:
    VideoSurfaceTanmatsu(int w, int h, GBC_Enum flags)
        : width(w)
        , height(h)
    {
        pixels = (uint8_t*)heap_caps_calloc(1, (size_t)w * h, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (pixels == nullptr) {
            ESP_LOGE(TAG, "No memory for a %dx%d surface", w, h);
        }
        if (flags & GBC_VISIBLE) {
            frontSurface = this;
        }
        ESP_LOGI(TAG, "Surface %dx%d flags %d%s", w, h, (int)flags, (flags & GBC_VISIBLE) ? " (visible)" : "");
    }

    virtual ~VideoSurfaceTanmatsu()
    {
        if (frontSurface == this) {
            display_present_wait();
            frontSurface = nullptr;
        }
        heap_caps_free(pixels);
    }

    virtual void* GetData() const
    {
        return pixels;
    }
    virtual int GetPitch() const
    {
        return width;
    }
    virtual bool IsAllocated() const
    {
        return false;
    }
    virtual void AddAttachedSurface(VideoSurface* surface)
    {
    }
    virtual bool IsReadyToBlit()
    {
        return true;
    }
    virtual bool LockWait()
    {
        return pixels != nullptr;
    }
    virtual bool Unlock()
    {
        return true;
    }

    virtual void Blt(const Rect& destRect, VideoSurface* src, const Rect& srcRect, bool mask)
    {
        VideoSurfaceTanmatsu* from = (VideoSurfaceTanmatsu*)src;
        int sx = srcRect.X, sy = srcRect.Y, w = srcRect.Width, h = srcRect.Height;
        int dx = destRect.X, dy = destRect.Y;

        // Clip against both surfaces, like SDL_BlitSurface.
        if (sx < 0) {
            w += sx;
            dx -= sx;
            sx = 0;
        }
        if (sy < 0) {
            h += sy;
            dy -= sy;
            sy = 0;
        }
        if (dx < 0) {
            w += dx;
            sx -= dx;
            dx = 0;
        }
        if (dy < 0) {
            h += dy;
            sy -= dy;
            dy = 0;
        }
        if (sx + w > from->width) {
            w = from->width - sx;
        }
        if (sy + h > from->height) {
            h = from->height - sy;
        }
        if (dx + w > width) {
            w = width - dx;
        }
        if (dy + h > height) {
            h = height - dy;
        }
        if (w <= 0 || h <= 0) {
            return;
        }

        for (int y = 0; y < h; y++) {
            memmove(pixels + (dy + y) * width + dx, from->pixels + (sy + y) * from->width + sx, w);
        }
    }

    virtual void FillRect(const Rect& rect, unsigned char color)
    {
        // Upstream's SDL2 backend fills Width+1 by Height+1; keep that.
        int x0 = rect.X < 0 ? 0 : rect.X;
        int y0 = rect.Y < 0 ? 0 : rect.Y;
        int x1 = rect.X + rect.Width + 1;
        int y1 = rect.Y + rect.Height + 1;
        if (x1 > width) {
            x1 = width;
        }
        if (y1 > height) {
            y1 = height;
        }
        for (int y = y0; y < y1; y++) {
            memset(pixels + y * width + x0, color, x1 - x0);
        }
    }

    void Render(uint16_t* out) const
    {
        const uint8_t* in = pixels;
        size_t count = (size_t)width * height;
        for (size_t i = 0; i < count; i++) {
            out[i] = palette565[in[i]];
        }
    }

    int width;
    int height;

private:
    uint8_t* pixels;
};

static void Draw_Cursor(uint16_t* out, int w, int h)
{
    if (cursor.Raw == nullptr || Get_Mouse_State() != 0) {
        return; // no cursor image yet, or the mouse is hidden
    }

    int x0 = (int)cursor.X - cursor.HotX;
    int y0 = (int)cursor.Y - cursor.HotY;
    for (int cy = 0; cy < cursor.H; cy++) {
        int y = y0 + cy;
        if (y < 0 || y >= h) {
            continue;
        }
        for (int cx = 0; cx < cursor.W; cx++) {
            int x = x0 + cx;
            uint8_t index = cursor.Raw[cy * cursor.W + cx];
            if (x >= 0 && x < w && index != 0) { // colour 0 is transparent
                out[y * w + x] = palette565[index];
            }
        }
    }
}

// Called by the engine's frame limiter (common/framelimit.cpp).
void Video_Render_Frame()
{
    if (frontSurface == nullptr || pictures[0] == nullptr || frontSurface->width != game_w
        || frontSurface->height != game_h) {
        static bool warned = false;
        if (!warned) {
            ESP_LOGW(TAG, "Nothing to render yet (surface %p, mode %dx%d)", (void*)frontSurface, game_w, game_h);
            warned = true;
        }
        return;
    }

    crashlog_progress();

    static unsigned frames = 0;
    if (frames < 3 || frames % 600 == 0) {
        ESP_LOGI(TAG, "Frame %u", frames);
    }
    frames++;

    // Two pictures: one is read by the PPA while the next one is drawn.
    uint16_t* picture = pictures[picture_index];
    picture_index ^= 1;

    frontSurface->Render(picture);
    Draw_Cursor(picture, game_w, game_h);
    display_present_async(picture);
}

/*
** Video
*/

Video::Video()
{
}

Video::~Video()
{
}

Video& Video::Shared()
{
    static Video video;
    return video;
}

VideoSurface* Video::CreateSurface(int w, int h, GBC_Enum flags)
{
    return new VideoSurfaceTanmatsu(w, h, flags);
}
