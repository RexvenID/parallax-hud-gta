// ParallaxHUD, map only, for SA-MP: the mod's 3D map takes the place of the stock map page. Everything else of the game
// (HUD, menus, start screen, loading screens) stays as it is.

#include <plugin.h>
#include <GameVersion.h>
#include <CMenuManager.h>
#include <safetyhook.hpp>

#include <cstdint>

#include "core/Crash.h"
#include "core/Guard.h"
#include "core/LoadedFiles.h"
#include "core/Log.h"
#include "core/Version.h"
#include "core/Watch.h"
#include "games/sa/Diagnostics.h"
#include "games/sa/Fonts.h"
#include "games/sa/GameLoop.h"
#include "games/sa/Hooks.h"
#include "games/sa/Icons.h"
#include "games/sa/MenuKeys.h"
#include "games/sa/map/MapBaking.h"
#include "games/sa/map/MapScreen.h"
#include "games/sa/map/ServerZones.h"

namespace
{
    namespace sa = parallax::sa;

    // CMenuManager::UserInput: keyboard, mouse and gamepad on the open page.
    constexpr std::uintptr_t kUserInput = 0x57FD70;
    // CMenuManager::DrawBackground draws the whole open page.
    constexpr std::uintptr_t kDrawBackground = 0x57B750;

    // The 3D map couldn't open: the stock map stays until the player leaves the page.
    bool gUseStockMap = false;

    SafetyHookInline& UserInputHook()
    {
        static SafetyHookInline hook;
        return hook;
    }

    SafetyHookInline& DrawBackgroundHook()
    {
        static SafetyHookInline hook;
        return hook;
    }

    bool OnMapPage(const CMenuManager& menu)
    {
        return menu.m_bMenuActive && !menu.m_bGameNotLoaded && menu.m_nCurrentMenuPage == MENUPAGE_MAP;
    }

    // Opens or closes the 3D map with the stock page. True while the 3D map covers it.
    bool FollowPage(const CMenuManager& menu)
    {
        if (!OnMapPage(menu))
        {
            gUseStockMap = false;
            sa::map_screen::Close();
            return false;
        }
        if (!sa::map_screen::IsOpen() && !gUseStockMap)
        {
            bool isOpen = false;
            parallax::Guarded("opening the map", [&isOpen] { isOpen = sa::map_screen::Open(); });
            gUseStockMap = !isOpen;
        }
        return sa::map_screen::IsOpen();
    }

    void __fastcall UserInput(CMenuManager* menu, void*)
    {
        parallax::watch::Beat();
        if (!FollowPage(*menu))
        {
            UserInputHook().thiscall<void>(menu);
            return;
        }
        parallax::Guarded("reading the keys of the map", [menu]
        {
            if (!sa::map_screen::TakesAllKeys())
            {
                if (sa::menu_keys::Pause() || (sa::menu_keys::Back() && !sa::map_screen::GoBack()))
                {
                    sa::map_screen::Close();
                    menu->SwitchToNewScreen(MENUPAGE_PAUSE_MENU);
                    return;
                }
            }
            sa::map_screen::HandleInput();
        });
    }

    void __fastcall DrawBackground(CMenuManager* menu, void*)
    {
        if (!FollowPage(*menu))
        {
            DrawBackgroundHook().thiscall<void>(menu);
            return;
        }
        parallax::Guarded("drawing the map", &sa::map_screen::Draw);
    }

    // The menu can close without any of the two above being called again.
    void CloseWithMenu()
    {
        if (sa::map_screen::IsOpen() && !OnMapPage(FrontEndMenuManager))
        {
            sa::map_screen::Close();
        }
    }

    // Constructed when the game loads the ASI; registers the plugin's event handlers.
    class ParallaxHUD
    {
    public:
        ParallaxHUD()
        {
            parallax::log::Open("ParallaxHUD.log");
            parallax::log::Info("ParallaxHUD map only {} ({}, {}), made on {}", parallax::kVersion, parallax::kBuild,
                                parallax::kBuildConfiguration, parallax::BuildTimeOf(this));
            parallax::crash::Install();
            sa::diagnostics::WriteBeginning();
            parallax::log::Info("Game: {}", plugin::GetGameVersionName());

            if (!plugin::IsSupportedGameVersion())
            {
                parallax::log::Warning("This game version is not supported. ParallaxHUD requires GTA SA 1.0 US "
                                       "and stays inactive.");
                return;
            }
            isInstalled_ = true;

            parallax::watch::Start();
            sa::game_loop::Install();
            sa::diagnostics::Install();
            sa::game_loop::BeforeFrame("reading the keys and the gamepad", &sa::menu_keys::Update);
            sa::game_loop::BeforeFrame("closing the map", &CloseWithMenu);
            sa::fonts::Install();
            sa::icons::Install();
            sa::map_baking::Install();
            sa::map_screen::Install();
            sa::server_zones::Install();

            // Drawing and input only work together.
            if (!sa::hooks::Create(DrawBackgroundHook(), kDrawBackground, reinterpret_cast<void*>(&DrawBackground),
                                   "CMenuManager::DrawBackground") ||
                !sa::hooks::Create(UserInputHook(), kUserInput, reinterpret_cast<void*>(&UserInput),
                                   "CMenuManager::UserInput"))
            {
                DrawBackgroundHook() = {};
                UserInputHook() = {};
                parallax::log::Error("The stock map stays");
                return;
            }

            parallax::log::Info("Started");
        }

        // Windows takes the mod away with the game.
        ~ParallaxHUD()
        {
            parallax::crash::OnProgramEnds(!isInstalled_ || sa::game_loop::HasClosed());
        }

        ParallaxHUD(const ParallaxHUD&) = delete;
        ParallaxHUD& operator=(const ParallaxHUD&) = delete;

    private:
        bool isInstalled_ = false;
    };

    ParallaxHUD gParallaxHUD;
}
