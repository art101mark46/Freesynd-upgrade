/*
 *  FreeSynd - a remake of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2010, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as 
 *  published by the Free Software Foundation, either version 3 of the
 *  License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of 
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *  See the GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>. 
 * 
 */

#include "system_sdl.h"

#ifdef HAVE_SDL_TTF
#include <SDL_ttf.h>
#endif

#ifdef HAVE_SDL_MIXER

#include "mixer/sdlmixeraudio.h"

#endif // HAVE_SDL_MIXER

#include <SDL_image.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <vector>
#include <format>
#include "utf8.h"

#include "fs-engine/config.h"
#include "fs-engine/sound/audio.h"
#include "fs-utils/io/file.h"
#include "fs-utils/log/log.h"
#include "fstexture_sdl.h"

namespace fs_eng {

SDL_Joystick *joy = NULL;

const int SystemSDL::kCursorWidth = 24;

struct SystemSDL::MenuFont {
#ifdef HAVE_SDL_TTF
    explicit MenuFont(TTF_Font *face) : face(face) {}
    ~MenuFont() { if (face) TTF_CloseFont(face); }
    TTF_Font *face;
#endif
};

SystemSDL::SystemSDL() {
    keyModState_ = 0;

    pCursorTexture_ = nullptr;
    pWindow_ = nullptr;
    pRenderer_ = nullptr;
}

SystemSDL::~SystemSDL() {
#ifdef HAVE_SDL_TTF
    clearMenuText();
    menuFonts_.clear();
    if (menuFontLibraryReady_) TTF_Quit();
#endif
    if (presentationTarget_) SDL_DestroyTexture(presentationTarget_);
    if (pCursorTexture_) {
        SDL_DestroyTexture(pCursorTexture_);
        pCursorTexture_ = nullptr;
    }

    if (audio_) {
        audio_->quit();
    }

    // Destroy SDL_Image Lib
    IMG_Quit();

    if (pRenderer_) {
        SDL_DestroyRenderer(pRenderer_);
        pRenderer_ = nullptr;
    }

    if (pWindow_) {
        SDL_DestroyWindow( pWindow_ );
        pWindow_ = nullptr;
    }

    SDL_Quit();
}

void SystemSDL::initialize(bool fullscreen) {
    LOG(Log::k_FLG_INFO, "SystemSDL", "initialize", ("initializing System SDL"))

    if (SDL_Init( SDL_INIT_VIDEO ) < 0) {
        throw InitializationFailedException(std::format("Critical error, SDL could not be initialized! SDL Error :  {}", SDL_GetError()));
    }

    pWindow_ = createWindow(fullscreen);

    if (pWindow_ == nullptr) {
        throw InitializationFailedException(std::format("Critical error, SDL could not be initialized! SDL Error :  {}", SDL_GetError()));
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    pRenderer_ = SDL_CreateRenderer(pWindow_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (pRenderer_ == nullptr) {
        throw InitializationFailedException(std::format("Critical error, SDL could not be initialized! SDL Error :  {}", SDL_GetError()));
    }

    // initialize the screen to black
    SDL_SetRenderDrawColor(pRenderer_, 0, 0, 0, 255);
    SDL_RenderClear(pRenderer_);
    if (SDL_RenderSetLogicalSize(pRenderer_, fs_eng::kScreenWidth, fs_eng::kScreenHeight) != 0) {
        throw InitializationFailedException(std::format("Could not set the logical screen size: {}", SDL_GetError()));
    }
    SDL_SetWindowMinimumSize(pWindow_, fs_eng::kScreenWidth, fs_eng::kScreenHeight);
    SDL_RenderSetIntegerScale(pRenderer_, SDL_TRUE);

    // Init SDL_Image library
    int sdlImgFlags = IMG_INIT_PNG;
    int initted = IMG_Init(sdlImgFlags);
    if ( (initted & sdlImgFlags) != sdlImgFlags ) {
        throw InitializationFailedException(std::format("Critical error, SDL_Image could not be initialized! SDL Error :  {}", IMG_GetError()));
    } else {
        // Load the cursor sprites
        if (loadCursorSprites()) {
            // Cursor movement is managed by the application
            SDL_ShowCursor(SDL_DISABLE);
        }
        // At first the cursor is hidden
        hideCursor();
        useMenuCursor();
    }

    // Audio initialization
#ifdef HAVE_SDL_MIXER
    audio_ = std::make_unique<SdlMixerAudio>();
#else
    audio_ = std::make_unique<DefaultAudio>();
#endif

    if (!audio_->init()) {
        FSINFO(Log::k_FLG_SND, "SystemSDL", "Init", ("Couldn't initialize Sound System : no sound will be played."))
    }

    // Be sure that we don't receive unusefull text events
    // TextInput are activated when user clicks in a textfield
    SDL_StopTextInput();
}

SDL_Window * SystemSDL::createWindow(bool fullscreen) {
    SDL_Window *sdlWindow = nullptr;
    if (fullscreen) {
        sdlWindow = SDL_CreateWindow("Freesynd",
                             SDL_WINDOWPOS_UNDEFINED,
                             SDL_WINDOWPOS_UNDEFINED,
                             0, 0,
                             SDL_WINDOW_FULLSCREEN_DESKTOP);
    } else {
        sdlWindow = SDL_CreateWindow("Freesynd",
                          SDL_WINDOWPOS_UNDEFINED,
                          SDL_WINDOWPOS_UNDEFINED,
                          fs_eng::kScreenWidth, fs_eng::kScreenHeight,
                          SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI
                          );
    }

    return sdlWindow;
}

void SystemSDL::showError(const char *errorMsg) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,
                                "Error in Freesynd",
                                errorMsg,
                                pWindow_);
    FSERR(Log::k_FLG_IO, "SystemSDL", "showError", (errorMsg));
}

/*!
 * Clear the screen with the black color.
 * @return True if ok.
 */
bool SystemSDL::clearScreen() {
    SDL_SetRenderDrawColor(pRenderer_, 0x00, 0x00, 0x00, 0xFF);
    return SDL_RenderClear(pRenderer_);
}

void SystemSDL::cyclePresentationFilter() {
    switch (presentationFilter_) {
    case PresentationFilter::Crisp:
        presentationFilter_ = PresentationFilter::SmoothMenus;
        break;
    case PresentationFilter::SmoothMenus:
        presentationFilter_ = PresentationFilter::SmoothAll;
        break;
    case PresentationFilter::SmoothAll:
        presentationFilter_ = PresentationFilter::Crisp;
        break;
    }
    updateDisplayTitle();
}

void SystemSDL::updateDisplayTitle() {
    const char *filters[] = {"Crisp pixels", "Smooth menus", "Smooth all"};
    std::string title = std::string("Freesynd - ") + filters[static_cast<int>(presentationFilter_)];
#ifdef HAVE_SDL_TTF
    title += modernMenuFont_ ? " / Modern font" : " / Classic font";
#endif
    SDL_SetWindowTitle(pWindow_, title.c_str());
}

#ifdef HAVE_SDL_TTF
void SystemSDL::clearMenuText() {
    for (const auto &[key, texture] : menuText_)
        if (texture) SDL_DestroyTexture(texture);
    menuText_.clear();
}

bool SystemSDL::loadMenuFont() {
    if (!menuFontPath_.empty()) return true;
    if (!menuFontLibraryReady_) {
        if (TTF_Init() != 0) {
            FSERR(Log::k_FLG_GFX, "SystemSDL", "loadMenuFont", ("SDL_ttf: %s", TTF_GetError()))
            return false;
        }
        menuFontLibraryReady_ = true;
    }

    std::filesystem::path profile;
    fs_utl::File::getUserConfFullPath(profile);
    const auto profileDir = profile.parent_path();
    const std::filesystem::path paths[] = {
        profileDir / "menu-font.ttf",
        profileDir / "menu-font.otf",
        fs_utl::File::getFreesyndDataFullPath("custom/fonts/BarlowSemiCondensed-SemiBold.ttf")
    };
    constexpr int probeSize = 16;
    for (const auto &path : paths) {
        const auto utf8 = path.u8string();
        std::string filename(utf8.begin(), utf8.end());
        if (auto *face = TTF_OpenFont(filename.c_str(), probeSize)) {
            menuFontPath_ = std::move(filename);
            menuFonts_.emplace(probeSize, std::make_unique<MenuFont>(face));
            return true;
        }
    }
    FSERR(Log::k_FLG_GFX, "SystemSDL", "loadMenuFont", ("Could not open a modern menu font: %s", TTF_GetError()))
    return false;
}

SDL_Texture *SystemSDL::rasterizeMenuText(const std::string &text, int pixelHeight) {
    if (text.empty() || text.size() > 2048) return nullptr;
    auto face = menuFonts_.find(pixelHeight);
    if (face == menuFonts_.end()) {
        face = menuFonts_.emplace(pixelHeight,
            std::make_unique<MenuFont>(TTF_OpenFont(menuFontPath_.c_str(), pixelHeight))).first;
    }
    if (!face->second->face) return nullptr;

    auto *surface = TTF_RenderUTF8_Blended(face->second->face, text.c_str(), {255, 255, 255, 255});
    if (!surface) return nullptr;
    auto *texture = SDL_CreateTextureFromSurface(pRenderer_, surface);
    SDL_FreeSurface(surface);
    if (texture) SDL_SetTextureScaleMode(texture, SDL_ScaleModeLinear);
    return texture;
}
#endif

bool SystemSDL::drawDisplayMenuText([[maybe_unused]] int x, [[maybe_unused]] int y,
    [[maybe_unused]] int width, [[maybe_unused]] int height, [[maybe_unused]] const std::string &text,
    [[maybe_unused]] bool highlighted) {
#ifdef HAVE_SDL_TTF
    if (!displayMenuFontEnabled() || width <= 0 || height <= 0 ||
        text.find_first_of("\r\n") != std::string::npos) return false;
    float sx, sy;
    SDL_RenderGetScale(pRenderer_, &sx, &sy);
    if (sx <= 0 || sy <= 0) return false;
    const int pixelHeight = std::clamp(static_cast<int>(std::lround(height * sy)), 6, 256);
    auto key = std::make_pair(text, pixelHeight);
    auto found = menuText_.find(key);
    if (found == menuText_.end()) {
        if (menuText_.size() >= 256) clearMenuText();
        found = menuText_.emplace(std::move(key), rasterizeMenuText(text, pixelHeight)).first;
    }
    auto *texture = found->second;
    if (!texture) return false;
    // Match the classic layout box so centred text and fixed controls stay aligned.
    const SDL_FRect destination{static_cast<float>(x), static_cast<float>(y),
        static_cast<float>(width), static_cast<float>(height)};
    const FSColor color = highlighted ? FSColor{146, 255, 116, 255} : FSColor{82, 191, 67, 255};
    SDL_SetTextureColorMod(texture, color.r, color.g, color.b);
    return SDL_RenderCopyF(pRenderer_, texture, nullptr, &destination) == 0;
#else
    return false;
#endif
}

void SystemSDL::beginFrame() {
    const bool smooth = presentationFilter_ == PresentationFilter::SmoothAll ||
        (presentationFilter_ == PresentationFilter::SmoothMenus && !expandedCanvas_);
    if (smooth) {
        if (!presentationTarget_ || presentationSize_.x != canvasSize_.x || presentationSize_.y != canvasSize_.y) {
            if (presentationTarget_) SDL_DestroyTexture(presentationTarget_);
            presentationTarget_ = SDL_CreateTexture(pRenderer_, SDL_PIXELFORMAT_RGBA8888,
                SDL_TEXTUREACCESS_TARGET, canvasSize_.x, canvasSize_.y);
            if (presentationTarget_) {
                SDL_SetTextureBlendMode(presentationTarget_, SDL_BLENDMODE_NONE);
                SDL_SetTextureScaleMode(presentationTarget_, SDL_ScaleModeLinear);
                presentationSize_ = canvasSize_;
            } else {
                FSERR(Log::k_FLG_GFX, "SystemSDL", "beginFrame", ("Could not allocate scaling buffer: %s", SDL_GetError()))
            }
        }
        if (presentationTarget_ && SDL_SetRenderTarget(pRenderer_, presentationTarget_) == 0) {
            compositingFrame_ = true;
            SDL_RenderSetScale(pRenderer_, 1.0f, 1.0f);
            SDL_RenderSetViewport(pRenderer_, nullptr);
        }
    }
    clearScreen();
}

void SystemSDL::updateScreen() {
    if (compositingFrame_) {
        compositingFrame_ = false;
        if (resetRenderTarget()) {
            clearScreen();
            const SDL_Rect destination{0, 0, canvasSize_.x, canvasSize_.y};
            SDL_RenderCopy(pRenderer_, presentationTarget_, nullptr, &destination);
        }
    }
    Point2D mouse;
    getMousePos(mouse);
    if (cursor_visible_ && inLogicalScreen(mouse.x, mouse.y)) {
        SDL_Rect dst;

        dst.x = mouse.x - cursor_hs_x_;
        dst.y = mouse.y - cursor_hs_y_;
        dst.w = dst.h = kCursorWidth;

        SDL_RenderCopy( pRenderer_, pCursorTexture_, &cursor_rect_, &dst );
    }

    // Flip screen
    SDL_RenderPresent( pRenderer_ );
}

bool SystemSDL::resetRenderTarget() {
    if (SDL_SetRenderTarget(pRenderer_, compositingFrame_ ? presentationTarget_ : nullptr)) {
        FSERR(Log::k_FLG_GFX, "SystemSDL", "resetRenderTarget", ("Critical error, Could not reset target texture! SDL Error : %s", SDL_GetError()))
        return false;
    }

    return true;
}

/*!
 * Set the viewport
 * @param x Origin of the viewport on the screen
 * @param y Origin of the viewport on the screen
 * @param width Width of the viewport
 * @param height Height of the viewport
 * @return True if setting the viewport is ok
 */
bool SystemSDL::setViewport(int x, int y, int width, int height) {
    SDL_Rect viewport;
    SDL_RenderGetViewport(pRenderer_, &viewport);
    SDL_Rect rect {viewport.x + x, viewport.y + y, width, height};
    if (SDL_RenderSetViewport(pRenderer_, &rect)) {
        FSERR(Log::k_FLG_GFX, "SystemSDL", "setViewport", ("Critical error, Could not set viewport! SDL Error : %s", SDL_GetError()))
        return false;
    }

    return true;
}
    
/*!
 * Reset the viewport to the default one
 * @return True if ok
 */
bool SystemSDL::resetViewport() {
    if (compositingFrame_) return SDL_RenderSetViewport(pRenderer_, nullptr) == 0;
    if (SDL_RenderSetLogicalSize(pRenderer_, canvasSize_.x, canvasSize_.y)) {
        FSERR(Log::k_FLG_GFX, "SystemSDL", "resetViewport", ("Critical error, Could not reset viewport! SDL Error : %s", SDL_GetError()))
        return false;
    }

    return true;
}

/*!
 * Using the keysym parameter, verify if the given key is a function key (ie
 * a not printable key) returns the corresponding entry in the KeyFunc enumeration.
 * \returns If key code is not a function key, returns KEY_UNKNOWN.
 */
void SystemSDL::setExpandedCanvas(bool expanded) {
    expandedCanvas_ = expanded;
    updateCanvasSize();
}

void SystemSDL::updateCanvasSize() {
    Point2D desired{fs_eng::kScreenWidth, fs_eng::kScreenHeight};
    if (expandedCanvas_) {
        int width = 0;
        int height = 0;
        if (SDL_GetRendererOutputSize(pRenderer_, &width, &height) != 0 ||
            width < desired.x || height < desired.y) return;

        // Keep pixel art sharp while giving larger windows more map space.
        const int scale = std::clamp((std::min)(width / 800, height / 500), 1, 3);
        desired = {width / scale, height / scale};
    }
    if (desired.x == canvasSize_.x && desired.y == canvasSize_.y) return;
    if (SDL_RenderSetLogicalSize(pRenderer_, desired.x, desired.y) == 0) {
        canvasSize_ = desired;
    } else {
        FSERR(Log::k_FLG_GFX, "SystemSDL", "updateCanvasSize", ("Could not resize canvas: %s", SDL_GetError()))
    }
}

void SystemSDL::fillKeyEvent(SDL_Keysym keysym, FS_Event &evtOut) {
    evtOut.type = EVT_KEY_DOWN;
    FS_Key key{};
    key.keyCode = kKeyCode_Unknown;
    key.modifiers = keysym.mod;
    if (keysym.scancode >= SDL_SCANCODE_1 && keysym.scancode <= SDL_SCANCODE_9) {
        key.numberRow = static_cast<uint8_t>(keysym.scancode - SDL_SCANCODE_1 + 1);
    }
    switch(keysym.sym) {
        case SDLK_ESCAPE: key.keyCode = kKeyCode_Escape; break;
        case SDLK_BACKSPACE: key.keyCode = kKeyCode_Backspace;break;
        case SDLK_SPACE: key.keyCode = kKeyCode_Space;break;
        case SDLK_RETURN: key.keyCode = kKeyCode_Return; break;
        case SDLK_DELETE: key.keyCode = kKeyCode_Delete;break;
        case SDLK_UP: key.keyCode = kKeyCode_Up;break;
        case SDLK_DOWN: key.keyCode = kKeyCode_Down;break;
        case SDLK_RIGHT: key.keyCode = kKeyCode_Right;break;
        case SDLK_LEFT: key.keyCode = kKeyCode_Left;break;
        case SDLK_INSERT: key.keyCode = kKeyCode_Insert;break;
        case SDLK_HOME: key.keyCode = kKeyCode_Home;break;
        case SDLK_END: key.keyCode = kKeyCode_End;break;
        case SDLK_PAGEUP: key.keyCode = kKeyCode_PageUp;break;
        case SDLK_PAGEDOWN: key.keyCode = kKeyCode_PageDown;break;
        case SDLK_F1: case SDLK_F2: case SDLK_F3: case SDLK_F4:
        case SDLK_F5: case SDLK_F6: case SDLK_F7: case SDLK_F8:
        case SDLK_F9: case SDLK_F10: case SDLK_F11: case SDLK_F12:
            key.keyCode = static_cast < FS_KeyCode > (kKeyCode_F1 + (keysym.sym - SDLK_F1));
            break;
        case SDLK_0: case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4:
        case SDLK_5: case SDLK_6: case SDLK_7: case SDLK_8: case SDLK_9:
            key.keyCode = static_cast < FS_KeyCode > (kKeyCode_0 + (keysym.sym - SDLK_0));
            break;
        case SDLK_a: case SDLK_b: case SDLK_c: case SDLK_d: case SDLK_e:
        case SDLK_f: case SDLK_g: case SDLK_h: case SDLK_i: case SDLK_j:
        case SDLK_k: case SDLK_l: case SDLK_m: case SDLK_n: case SDLK_o:
        case SDLK_p: case SDLK_q: case SDLK_r: case SDLK_s: case SDLK_t:
        case SDLK_u: case SDLK_v: case SDLK_w: case SDLK_x: case SDLK_y:
        case SDLK_z:
            key.keyCode = static_cast < FS_KeyCode > (kKeyCode_A + (keysym.sym - SDLK_a));
            break;
        case SDLK_KP_PLUS: key.keyCode = kKeyCode_Plus; break;
        case SDLK_KP_MINUS: key.keyCode = kKeyCode_Minus; break;
        default:
            // unused key
            break;
    }

    evtOut.key.key = key;
    evtOut.key.keyMods = keyModState_;
}

//! Pumps an event from the event queue
/*!
 * Watch the event queue and dispatch events.
 * - keyboard events : when a modifier key is pressed,
 * the system does not dispatch the event to the application:
 * it stores the key state and then passes the complete state
 * when a regular key is pressed. So that the application knows
 * if multiple modifier keys are pressed at the same time (ie Ctrl/Shift)
 */
bool SystemSDL::pumpEvents(FS_Event &evtOut) {
    SDL_Event evtIn;

    evtOut.type = EVT_NONE;

    while (evtOut.type == EVT_NONE && SDL_PollEvent(&evtIn)) {
        switch (evtIn.type) {
        case SDL_WINDOWEVENT:
            if (evtIn.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                evtIn.window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED) updateCanvasSize();
            break;
        case SDL_QUIT:
            evtOut.quit.type = EVT_QUIT;
            break;
        case SDL_TEXTINPUT:
            {
            evtOut.key.type = EVT_KEY_DOWN;
            evtOut.key.key.keyCode = kKeyCode_Text;
            evtOut.key.key.repeat = false;
            evtOut.key.key.numberRow = 0;
            evtOut.key.key.modifiers = keyModState_;
            // ensure we have only one character in the event as SDL_TEXTINPUT can have a long text
            // which should not be the case in our game
            char* w = evtIn.text.text;
            evtOut.key.key.codePoint = utf8::next(w, evtIn.text.text + SDL_TEXTINPUTEVENT_TEXT_SIZE);
            evtOut.key.keyMods = keyModState_;
            }
            break;
        case SDL_KEYDOWN:
            {
            if (evtIn.key.keysym.sym == SDLK_RETURN && (evtIn.key.keysym.mod & KMOD_ALT)) {
                if (!evtIn.key.repeat) {
                    const bool fullscreen = (SDL_GetWindowFlags(pWindow_) & SDL_WINDOW_FULLSCREEN) != 0;
                    if (SDL_SetWindowFullscreen(pWindow_, fullscreen ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP) != 0) {
                        FSERR(Log::k_FLG_GFX, "SystemSDL", "pumpEvents", ("Could not change fullscreen mode: %s", SDL_GetError()))
                    }
                }
                break;
            }
#ifdef HAVE_SDL_TTF
            if (evtIn.key.keysym.sym == SDLK_F6 && (evtIn.key.keysym.mod & KMOD_CTRL)) {
                if (!evtIn.key.repeat) {
                    modernMenuFont_ = !modernMenuFont_ && loadMenuFont();
                    updateDisplayTitle();
                }
                break;
            }
#endif
            if (evtIn.key.keysym.sym == SDLK_F7 && (evtIn.key.keysym.mod & KMOD_CTRL)) {
                if (!evtIn.key.repeat) cyclePresentationFilter();
                break;
            }
            if (evtIn.key.keysym.sym == SDLK_F10 && (evtIn.key.keysym.mod & KMOD_CTRL)) {
                if (!evtIn.key.repeat) {
                    const auto integer = SDL_RenderGetIntegerScale(pRenderer_);
                    SDL_RenderSetIntegerScale(pRenderer_, integer ? SDL_FALSE : SDL_TRUE);
                }
                break;
            }
            const auto symbol = evtIn.key.keysym.sym;
            if (evtIn.key.repeat && ((symbol >= SDLK_F1 && symbol <= SDLK_F12) ||
                (symbol >= SDLK_0 && symbol <= SDLK_9) || symbol == SDLK_p)) break;

            // Check if key pressed is a modifier
            switch(evtIn.key.keysym.sym) {
                case SDLK_RSHIFT:
                    keyModState_ = keyModState_ | KMD_RSHIFT;
                    break;
                case SDLK_LSHIFT:
                    keyModState_ = keyModState_ | KMD_LSHIFT;
                    break;
                case SDLK_RCTRL:
                    keyModState_ = keyModState_ | KMD_RCTRL;
                    break;
                case SDLK_LCTRL:
                    keyModState_ = keyModState_ | KMD_LCTRL;
                    break;
                case SDLK_RALT:
                    keyModState_ = keyModState_ | KMD_RALT;
                    break;
                case SDLK_LALT:
                    keyModState_ = keyModState_ | KMD_LALT;
                    break;
                default:
                    // We pass the event only if it's not a allowed modifier key
                    // Plus, the application receives event only when key is pressed
                    // not released.
                    fillKeyEvent(evtIn.key.keysym, evtOut);
                    evtOut.key.key.repeat = evtIn.key.repeat != 0;
                    break;
                } // end switch
            } // end case SDL_KEYDOWN
            break;
        case SDL_KEYUP:
            {
            switch(evtIn.key.keysym.sym) {
                case SDLK_RSHIFT:
                    keyModState_ = keyModState_ & ~KMD_RSHIFT;
                    break;
                case SDLK_LSHIFT:
                    keyModState_ = keyModState_ & ~KMD_LSHIFT;
                    break;
                case SDLK_RCTRL:
                    keyModState_ = keyModState_ & ~KMD_RCTRL;
                    break;
                case SDLK_LCTRL:
                    keyModState_ = keyModState_ & ~KMD_LCTRL;
                    break;
                case SDLK_RALT:
                    keyModState_ = keyModState_ & ~KMD_RALT;
                    break;
                case SDLK_LALT:
                    keyModState_ = keyModState_ & ~KMD_LALT;
                    break;
                default:
                    break;
            }
            }
            break;
        case SDL_MOUSEWHEEL: {
            Point2D point;
            getMousePos(point);
            evtOut.wheel = {EVT_MSE_WHEEL, point.x, point.y,
                evtIn.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -evtIn.wheel.y : evtIn.wheel.y};
            break;
        }
        case SDL_MOUSEBUTTONUP:
            evtOut.button.type = EVT_MSE_UP;
            evtOut.button.x = evtIn.button.x;
            evtOut.button.y = evtIn.button.y;
            evtOut.button.button = evtIn.button.button;
            evtOut.button.keyMods = keyModState_;
            break;
        case SDL_MOUSEBUTTONDOWN:
            if (!inLogicalScreen(evtIn.button.x, evtIn.button.y)) break;
            evtOut.button.type = EVT_MSE_DOWN;
            evtOut.button.x = evtIn.button.x;
            evtOut.button.y = evtIn.button.y;
            evtOut.button.button = evtIn.button.button;
            evtOut.button.keyMods = keyModState_;
            break;
        case SDL_MOUSEMOTION:
            evtOut.motion.type = EVT_MSE_MOTION;
            evtOut.motion.x = evtIn.motion.x;
            evtOut.motion.y = evtIn.motion.y;
            evtOut.motion.state = evtIn.motion.state;
            evtOut.motion.keyMods = keyModState_;
            break;
        default:
            break;
        }
    }

    return evtOut.type != EVT_NONE;
}

std::string SystemSDL::clipboardText() {
    char *text = SDL_GetClipboardText();
    if (!text) return {};
    std::string value(text);
    SDL_free(text);
    return value;
}

bool SystemSDL::isKeyDown(FS_KeyCode key) const {
    if (!(SDL_GetWindowFlags(pWindow_) & SDL_WINDOW_INPUT_FOCUS)) return false;
    SDL_Keycode symbol = SDLK_UNKNOWN;
    switch (key) {
    case kKeyCode_Up: symbol = SDLK_UP; break;
    case kKeyCode_Down: symbol = SDLK_DOWN; break;
    case kKeyCode_Left: symbol = SDLK_LEFT; break;
    case kKeyCode_Right: symbol = SDLK_RIGHT; break;
    default:
        if (key >= kKeyCode_A && key <= kKeyCode_Z) symbol = SDLK_a + key - kKeyCode_A;
        break;
    }
    return symbol != SDLK_UNKNOWN && SDL_GetKeyboardState(nullptr)[SDL_GetScancodeFromKey(symbol)];
}

void SystemSDL::delay(uint32_t msec) {
    SDL_Delay(msec);
}

uint32_t SystemSDL::getTicks() {
    return SDL_GetTicks();
}

bool like(int a, int b) {
    return a == b || a == b - 1 || a == b + 1;
}

/*!
 * Draw a point on the screen at given position
 * @param position 
 * @param color 
 */
void SystemSDL::drawPoint (Point2D position, fs_eng::FSColor color) {
    SDL_SetRenderDrawColor( pRenderer_, color.r, color.g, color.b, color.a );
    SDL_RenderDrawPoint(pRenderer_, position.x, position.y);
}

/*!
 * Draw a vertical line with given length and color
 * @param start The starting point of the line
 * @param length The length of the line
 * @param color Color of the line
 */
void SystemSDL::drawVLine(Point2D start, int length, fs_eng::FSColor color) {
    SDL_SetRenderDrawColor( pRenderer_, color.r, color.g, color.b, color.a );
    SDL_RenderDrawLine( pRenderer_, start.x, start.y, start.x, start.y + length );
}

/*!
 * Draw a horizontal line with given length and color
 * @param start The starting point of the line
 * @param length The length of the line
 * @param color Color of the line
 */
void SystemSDL::drawHLine(Point2D start, int length, fs_eng::FSColor color) {
    SDL_SetRenderDrawColor( pRenderer_, color.r, color.g, color.b, color.a );
    SDL_RenderDrawLine( pRenderer_, start.x, start.y, start.x + length, start.y );
}

/*!
 * Draw a vertical line of the given length which is composed of segments of dashLength and space of same size.
 * @param start The starting point of the line
 * @param length The length of the line
 * @param dashLength This is the length of a segment. Drawn segments and not drawn segment have the same size
 * @param dashOffset This value is used to animate the dashline. Its maximum is twice of dashLength.
 * @param color Color of the line
 */
void SystemSDL::drawDashedVLine(Point2D start, int length, int dashLength, int dashOffset, fs_eng::FSColor color) {
    // dashOffset cannot be longer than 2 times the length of a segment
    // knowing that drawn and non drawn segments are equals
    dashOffset %= 2 * dashLength;
    Point2D end = start.add(0, length);

    SDL_SetRenderDrawColor( pRenderer_, color.r, color.g, color.b, color.a );
   
    Point2D segmentStart = start;
    Point2D segmentEnd = start;

    if (dashOffset <= dashLength) {
        segmentEnd.y += dashOffset;
    } else {
        segmentStart.y += (dashOffset - dashLength);
        segmentEnd.y = (segmentStart.y + dashLength);
    }
    SDL_RenderDrawLine(pRenderer_, segmentStart.x, segmentStart.y, segmentEnd.x, segmentEnd.y);
    // distance done is the accumulation of draw segment and non drawn segment
    int distanceDone = dashOffset;

    int i=0;
    while (distanceDone < length && i < 100) {
        if (segmentEnd.y + dashLength > end.y) {
            break;
        }
        segmentStart.y = segmentEnd.y + dashLength;
        segmentEnd.y = (segmentStart.y + dashLength > end.y) ? end.y : segmentStart.y + dashLength;
        SDL_RenderDrawLine(pRenderer_, segmentStart.x, segmentStart.y, segmentEnd.x, segmentEnd.y);
        distanceDone += dashLength + (segmentEnd.y - segmentStart.y);
        i++;
    }
}

/*!
 * Draw a horizontal line of the given length which is composed of segments of dashLength and space of same size.
 * @param start The starting point of the line
 * @param length The length of the line
 * @param dashLength This is the length of a segment. Drawn segments and not drawn segment have the same size
 * @param dashOffset This value is used to animate the dashline. Its maximum is twice of dashLength.
 * @param color Color of the line
 */
void SystemSDL::drawDashedHLine(Point2D start, int length, int dashLength, int dashOffset, fs_eng::FSColor color) {
    // dashOffset cannot be longer than 2 times the length of a segment
    // knowing that drawn and non drawn segments are equals
    dashOffset %= 2 * dashLength;
    Point2D end = start.add(length, 0);

    SDL_SetRenderDrawColor( pRenderer_, color.r, color.g, color.b, color.a );
   
    Point2D segmentStart = start;
    Point2D segmentEnd = start;

    if (dashOffset <= dashLength) {
        segmentEnd.x += dashOffset;
    } else {
        segmentStart.x += (dashOffset - dashLength);
        segmentEnd.x = (segmentStart.x + dashLength);
    }
    SDL_RenderDrawLine(pRenderer_, segmentStart.x, segmentStart.y, segmentEnd.x, segmentEnd.y);
    // distance done is the accumulation of draw segment and non drawn segment
    int distanceDone = dashOffset;

    int i=0;
    while (distanceDone < length && i < 100) {
        if (segmentEnd.x + dashLength > end.x) {
            break;
        }
        segmentStart.x = segmentEnd.x + dashLength;
        segmentEnd.x = (segmentStart.x + dashLength > end.x) ? end.x : segmentStart.x + dashLength;
        SDL_RenderDrawLine(pRenderer_, segmentStart.x, segmentStart.y, segmentEnd.x, segmentEnd.y);
        distanceDone += dashLength + (segmentEnd.x - segmentStart.x);
        i++;
    }
}

/*!
 * Draw a line from start to end points with given color.
 * @param start 
 * @param end 
 * @param color 
 */
void SystemSDL::drawLine(Point2D start, Point2D end, fs_eng::FSColor color) {
    SDL_SetRenderDrawColor( pRenderer_, color.r, color.g, color.b, color.a );
    SDL_RenderDrawLine( pRenderer_, start.x, start.y, end.x, end.y );
}

/*!
 * Draw a rect with given color
 * @param pos
 * @param width 
 * @param height 
 * @param color 
 */
void SystemSDL::drawRect(Point2D pos, int width, int height, fs_eng::FSColor color) {
    SDL_Rect outlineRect = { pos.x, pos.y, width, height};
    SDL_SetRenderDrawColor( pRenderer_, color.r, color.g, color.b, color.a );
    SDL_RenderDrawRect( pRenderer_, &outlineRect );
}

/*!
 * Draw a rect filled with given color
 * @param pos 
 * @param width 
 * @param height 
 * @param color 
 */
void SystemSDL::drawFillRect(Point2D pos, int width, int height, fs_eng::FSColor color) {
    SDL_Rect outlineRect = { pos.x, pos.y, width, height};
    SDL_SetRenderDrawColor( pRenderer_, color.r, color.g, color.b, color.a );
    SDL_RenderFillRect( pRenderer_, &outlineRect );
}

/*!
 * This method uses the SDL_Image library to load a file called
 * cursors/cursors.png under the root path.
 * The file is loaded into the cursor surface.
 * \return False if the loading has failed. If it's the case,
 * pCursorSurface_ will be NULL.
 */
bool SystemSDL::loadCursorSprites() {
    LOG(Log::k_FLG_GFX, "SystemSDL", "loadCursorSprites", ("loading cursor sprites from file cursors/cursors.png"))
    cursor_rect_.w = cursor_rect_.h = kCursorWidth;

    SDL_Surface* pLoadedSurface = IMG_Load(fs_utl::File::getFreesyndDataFullPath("cursors/cursors.png").c_str());

    if (!pLoadedSurface) {
        FSERR(Log::k_FLG_GFX, "SystemSDL", "loadCursorSprites", ("Cannot load cursors image : %s", IMG_GetError()))
        return false;
    }

    pCursorTexture_ = SDL_CreateTextureFromSurface( pRenderer_, pLoadedSurface );

    //Get rid of old loaded surface
    SDL_FreeSurface( pLoadedSurface );

    if( pCursorTexture_ == nullptr ) {
        FSERR(Log::k_FLG_GFX, "SystemSDL", "loadCursorSprites", ("Cannot create cursor texture : %s", SDL_GetError()))
        return false;
    }

    return true;
}

/*!
 * Returns the mouse pointer coordinates using SDL_GetMouseState.
 * \param point The mouse coordinate.
 * \return See SDL_GetMouseState.
 */
uint32_t SystemSDL::getMousePos(Point2D &point) {
    int x, y;
    const auto state = SDL_GetMouseState(&x, &y);
    float logicalX, logicalY;
    SDL_RenderWindowToLogical(pRenderer_, x, y, &logicalX, &logicalY);
    point.x = static_cast<int>(std::floor(logicalX));
    point.y = static_cast<int>(std::floor(logicalY));
    return state;
}

bool SystemSDL::inLogicalScreen(int x, int y) const {
    return x >= 0 && y >= 0 && x < canvasSize_.x && y < canvasSize_.y;
}

void SystemSDL::hideCursor() {
    if (pCursorTexture_!= NULL) {
        cursor_visible_ = false;
    } else {
        // Custom cursor surface doesn't
        // exists so use the default SDL Cursor
        SDL_ShowCursor(SDL_DISABLE);
    }
}

void SystemSDL::showCursor() {
    if (pCursorTexture_ != NULL) {
        cursor_visible_ = true;
    } else {
        // Custom cursor surface doesn't
        // exists so use the default SDL Cursor
        SDL_ShowCursor(SDL_ENABLE);
    }
}

void SystemSDL::useMenuCursor() {
    cursor_rect_.x = cursor_rect_.y = 0;
    cursor_hs_x_ = cursor_hs_y_ = 0;
}

void SystemSDL::usePointerCursor() {
    cursor_rect_.x = 24;
    cursor_rect_.y = 0;
    cursor_hs_x_ = cursor_hs_y_ = 0;
}

void SystemSDL::usePointerYellowCursor() {
    cursor_rect_.x = 24;
    cursor_rect_.y = 24;
    cursor_hs_x_ = cursor_hs_y_ = 0;
}

void SystemSDL::useTargetCursor() {
    cursor_rect_.x = 48;
    cursor_rect_.y = 0;
    cursor_hs_x_ = cursor_hs_y_ = 10;
}

void SystemSDL::useTargetRedCursor() {
    cursor_rect_.x = 72;
    cursor_rect_.y = 0;
    cursor_hs_x_ = cursor_hs_y_ = 10;
}

void SystemSDL::usePickupCursor() {
    cursor_rect_.x = 0;
    cursor_rect_.y = 24;
    cursor_hs_x_ = cursor_hs_y_ = 2;
}

/*!
 * Calls SDL_StartTextInput() will tell SDL2 to send SDL_TEXTINPUT events.
 * This method is called when a textfield widget receives focus.
 */
void SystemSDL::startReceiveText() {
    SDL_StartTextInput();
}

/*!
 * Calls SDL_StartTextInput() will tell SDL2 to stop sendeing SDL_TEXTINPUT events.
 * This method is called when a textfield widget loses focus.
 */
void SystemSDL::stopReceiveText() {
    SDL_StopTextInput();
}

std::unique_ptr<FSTexture> SystemSDL::createTexture() {
    return std::make_unique<FSTextureSDL>(pRenderer_);
}

/*!
 * Call SDL_GetPreferredLocales() to get the locales for the system.
 * If there is an error, return English silently.
 * @return If no language matches the system locales, return English
 */
fs_eng::FS_Lang SystemSDL::getLanguageFromSystem() {
    fs_eng::FS_Lang resLang = fs_eng::ENGLISH;
    SDL_Locale * locales = SDL_GetPreferredLocales();
    if (locales != NULL) {
        SDL_Locale *pLocale = locales;
        while (pLocale->language != NULL) {
            std::string lang(pLocale->language);
            if (lang.compare("en") == 0) {
                resLang = fs_eng::ENGLISH;
                break;
            } else if (lang.compare("fr") == 0) {
                resLang = fs_eng::FRENCH;
                break;
            } else if (lang.compare("it") == 0) {
                resLang = fs_eng::ITALIAN;
                break;
            } if (lang.compare("de") == 0) {
                resLang = fs_eng::GERMAN;
                break;
            }
            pLocale++;
        }
    }

    SDL_free(locales);
    return resLang;
}

}
