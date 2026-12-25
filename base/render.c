// 
// Main thread CGA luts and rendering routines.
//
// On initialization, some luts are computed for the various CGA combinations of
// background color and palette, so that rendering can transform four pixels at a time.

#include "render.h"
#include "shared.h"
#include "sdl.h"

#include <assert.h>

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;

static int64_t elapsed;

// The 16 possible CGA colors
uint32_t cga_color_triplets[] = {
    0x000000,  //  Black         0
    0x0000AA,  //  Blue          1
    0x00AA00,  //  Green         2
    0x00AAAA,  //  Cyan          3
    0xAA0000,  //  Red           4
    0xAA00AA,  //  Magenta       5
    0xAA5500,  //  Brown         6
    0xAAAAAA,  //  LightGray     7
    0x555555,  //  DarkGray      8
    0x5555FF,  //  LightBlue.    9
    0x55FF55,  //  LightGreen    10
    0x55FFFF,  //  LightCyan     11
    0xFF5555,  //  LightRed      12
    0xFF55FF,  //  LightMagenta  13
    0xFFFF55,  //  Yellow        14
    0xFFFFFF,  //  White         15
};

// The four CGA palettes.
//
// The first element is the bgcolor and can be changed to any of the 16 colors, meaning
// there are 64 palette combinations in total.
//
uint32_t cga_palettes[4][4] = { {0,10,12,14},      // Black, LightGreen, LightRed, Yellow
                                {0,11,13,15},      // Black, LightCyan, LightMagenta, White
                                {0,2,4,6},         // Black, Green, Red, Brown
                                {0,3,5,7} };       // Black, Cyan, Magenta, LightGray

#define USETRUECOLOR

#ifdef USETRUECOLOR
typedef uint32_t PixelType;
#else
typedef uint16_t PixelType;
#endif

// Storage for luts for the 64 possible combinations
//
// lookup key    = bg_color, palette, input byte value
// output value  = 4 pixels (16 bytes if truecolor, 8 bytes if not)
static PixelType pixlut[16][4][256][4];

#include "include/base/render_proto.h"

struct Fog fog = { .enabled = false, .top = 200 };

// 4x4 ordered dither. Fog thickens with depth below its top, to at most 6 of
// every 16 pixels, so the terrain still reads through it.
static const uint8_t bayer4[4][4] = {
    {  0,  8,  2, 10 },
    { 12,  4, 14,  6 },
    {  3, 11,  1,  9 },
    { 15,  7, 13,  5 },
};

// Paint the fog over the open air (color 0) between fog.top and the ground, in
// the palette's color 3. Strictly CGA: the mist is a dither of an existing ink.
static void render_fog(PixelType *base, int pitch_px)
{
    int top = fog.top;
    if (top < 0) top = 0;
    if (top >= 200) return;
    uint32_t c = 0xff000000 | cga_color_triplets[cga_palettes[fb.palette][3]];
    PixelType ink = (PixelType) c;
    if (sizeof(PixelType) == 2)
        ink = (PixelType) ((((c >> 28) & 0xf) << 12) | (((c >> 20) & 0xf) << 8) |
                           (((c >> 12) & 0xf) << 4) | ((c >> 4) & 0xf));

    for (int x = 0; x < 320; x++) {
        int g = fog.ground[x];
        if (g > 200) g = 200;
        for (int y = top; y < g; y++) {
            int level = 1 + (y - top) / 4;        // 1..6 of 16
            if (level > 6) level = 6;
            if (bayer4[y & 3][x & 3] >= level) continue;
            uint8_t byte = fb.pixels[y * BYTES_PER_LINE + x / 4];
            if ((byte >> ((3 - x % 4) * 2)) & 3) continue;   // only open air
            base[y * pitch_px + x] = ink;
        }
    }
}

// Initialize Rendering
//     Init SDL and create a window of the right dimensions
//     Create a streaming texture to blit pixels onto
//     Compute the lookup tables to speedup render
void render_init(int renderscale)
{
    int rc = SDL_Init(SDL_INIT_EVERYTHING);
    assert(rc == 0);

    window = SDL_CreateWindow("chopper3", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
            320 * renderscale, 200 * renderscale, SDL_WINDOW_RESIZABLE);
    assert(window);

    SDL_CaptureMouse(SDL_TRUE);
    SDL_SetRelativeMouseMode(SDL_TRUE);

    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    assert(renderer);

    // Any window size shows the whole 320x200 screen, scaled and letterboxed
    // (issue #26). Pixels stay square, no 4:3 stretch, and whole-number scales
    // only, so every CGA pixel is the same size and dither fills don't band.
    SDL_RenderSetLogicalSize(renderer, 320, 200);
    SDL_RenderSetIntegerScale(renderer, SDL_TRUE);

    texture = SDL_CreateTexture(
            renderer,
            sizeof(PixelType) == 4 ? SDL_PIXELFORMAT_ARGB8888 : SDL_PIXELFORMAT_ARGB4444,
            SDL_TEXTUREACCESS_STREAMING,
            320, 200);

    assert(texture);

    for (int bg = 0; bg < 16; ++bg)         // for each possible bg color index
    for (int pal = 0; pal < 4; ++pal)       // for each possible palette index
    for (int k = 0; k < 256; ++k)           // for each possible input byte value
    {
        // note - each input byte contains 4 pixels at 2bpp and will produce 4 output pixels
        for (int i = 0; i < 4; ++i)         // for each possible pixel index
        {
            uint8_t byte = k;
            int pi = (byte >> (6-i*2)) & 0x3;                  // 2-bit pixel value at this index
            int ci = (pi == 0) ? bg : cga_palettes[pal][pi];   // determine color index based on pixel value
                                                               // (either bg or from palette)
            uint32_t big_color = 0xff000000 | cga_color_triplets[ci]; // now color index is determined, lookup
                                                                      // the appropriate CGA color

            // truncate color to 16 bit if thats all we need.
            uint16_t sml_color = 
                (((big_color >> 28) & 0xf) << 12) |
                (((big_color >> 20) & 0xf) << 8) |
                (((big_color >> 12) & 0xf) << 4) |
                ((big_color >> 4) & 0xf);

            // Store the pixel in the right place in the lut

            if (sizeof(PixelType) == 4)
                pixlut[bg][pal][byte][i] = big_color;
            else
                pixlut[bg][pal][byte][i] = sml_color;
        }
    }
}

// API for the TP emu layer (game thread) to write to the framebuffer.

// Render the framebuffer.
//
//     Uses the pixlut to copy the framebuffer to the streaming texture four pixels at a time.
//     Does an SDL_RenderCopy to get it to the screen (scaling by renderscale happens here)
//     Finally, do a flip by using SDL_RenderPresent
void render()
{
    PixelType *out;
    int pitch;
    SDL_LockTexture(texture, NULL, (void**) &out, &pitch);
    PixelType *base = out;

    int64_t tick = threadnanos();

    for (int i = 0; i < 200 * BYTES_PER_LINE; ++i)
    {
        memcpy(out, &pixlut[fb.bkcolor][fb.palette][fb.pixels[i]], sizeof(PixelType) * 4);
        out += 4; // 4 pixels (not bytes)
    }

    if (fog.enabled || fog.weather) render_fog(base, pitch / (int) sizeof(PixelType));

    int64_t tock = threadnanos();

    SDL_UnlockTexture(texture);

    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);   // ( the letterbox bars )
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, texture, NULL, NULL);
    SDL_RenderPresent(renderer);

    elapsed += (tock - tick);
}

// F11 / Alt+Enter (issue #26): main thread only, the game never sees the key.
// Not persisted; every launch starts windowed.
void render_toggle_fullscreen()
{
    bool full = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0;
    SDL_SetWindowFullscreen(window, full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
}
