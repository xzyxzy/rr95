from pathlib import Path
import unittest

from scripts.game_functions import definitions, manifest_sources, resolve_win64

PROJECT = Path(__file__).resolve().parent.parent


def read(arch):
    """Every src/game function body, and every file's text, as one architecture compiles them."""
    bodies, files = {}, {}
    for name in manifest_sources(PROJECT):
        text = resolve_win64((PROJECT / "src/game" / name).read_bytes().decode("latin-1"), arch == "x64")
        files[name] = text
        for found in definitions(text):
            bodies.setdefault(found["name"], []).append((name, text[found["body"]:found["end"]]))
    return bodies, files


X86, X86_FILES = read("x86")
X64, X64_FILES = read("x64")


class GameHookTests(unittest.TestCase):
    def body(self, name, readings=X86):
        found = readings.get(name, [])
        self.assertEqual(len(found), 1, f"{name} must have one definition")
        return found[0][1]

    def assert_markers(self, expected, readings=X86):
        for name, markers in expected.items():
            with self.subTest(function=name):
                body = self.body(name, readings)
                for marker in markers:
                    self.assertIn(marker, body)

    def test_menu_audio_and_input_hooks(self):
        self.assert_markers({
            "OpenMusicStream": ("rr95_hq_music_open_wave(pszSong, pszPath,",
                                "rr95_music_wave_data(&g_MusicStream.hmmio,",
                                "rr95_hq_music_segment_size(g_MusicStream.hmmio,",
                                "rr95_hq_music_buffer_size(g_MusicStream.hmmio,"),
            "CloseMusicStream": ("rr95_hq_music_stream_active(g_MusicStream.hmmio)",
                                 "if ((!g_bMusicStreamIdle || hqStream)",
                                 "g_MusicStream.pBuffer = 0;",
                                 "rr95_music_timer_stop(g_uMusicTimer);"),
            "PauseMusicStream": ("rr95_music_timer_stop(g_uMusicTimer);",),
            "SwitchMusicSong": ("rr95_music_timer_stop(g_uMusicTimer);",),
            "ResumeMusicStream": ("rr95_music_timer_start(MUSIC_TIMER_MS, MUSIC_TIMER_RESOLUTION, MusicTimerProc)",),
            "MusicThreadProc": ("rr95_hq_music_refresh_menu(msg.message, apszSongs[g_nStreamingSong])",),
            "BeginControlRebind": ("rr95_gamepad_glyphs_begin(pControl)",),
            "InitializeTextInput": ("g_uTextInputMaxLength = nCapacity - 1; rr95_text_entry(1);",),
            "HandleDialogKeyboard": ("rr95_text_entry(0); g_pTextInputControl->dwDrawFlags = nKey;",),
            "ApplyControlDefaults": ("rr95_gamepad_glyphs_defaults(pControl)",),
            "SwitchScreen": ("rr95_display_menu_prepare(nScreen)",
                             "rr95_menu_nav_screen(nScreen, g_aMenuScreens[nScreen].pControls"),
            "DrawDialogMessage": ("rr95_display_menu_heading(nId)",
                                  "nTextWidth = rect.right; rect.right = rr95_options_shadow_width(g_dwCurrentScreen, nId, rect.right);",
                                  "rr95_wide_menu_message(g_hPopupMessageWindow, &rect, dwFlags)"),
            "DrawDialogText": ("rr95_display_menu_draw_help(hWnd, nFormat)",
                               "rr95_wide_menu_text(hWnd, &rect, nFormat, dwFlags)",
                               "rr95_menu_help_shadow_height(hWnd, nY, rect.bottom + 16)",
                               "rr95_menu_help_shadow_draw(hWnd, &rect)"),
            "PlayVideoClip": ("!g_dwVideoMode && !rr95_showroom_play(pszVideo)",
                              "rr95_videos_asset(BuildAssetPath,"),
            "PlayScreenTransitionVideo": ("rr95_skip_intro_enabled()", "rr95_skip_intro()"),
            "GetRacerResponse": ("[rr95_klub_grudge_enabled() ? CharacterToRacerIndex((char)wBiker) : wBiker].bBikerId",
                                 "SCHMOOZE_SCORE(rr95_klub_grudge_row(nOpponent), nBiker)"),
            "IntegrateBikeLeanAngle": ("else if (!rr95_lean_fix_enabled() || !nInput) nLean -= nStep;",
                                       "else if (!rr95_lean_fix_enabled() || !nInput) nLean += nStep;"),
            "LoadBikerFrameTables": ("else rr95_punch_shadow_fix(g_aShadowFrames[RR95_PUNCH_SHADOW_FRAME].pPixels",),
            "ProcessJoystickInput": ("SetAxisValue(nControl, rr95_symmetric_steering_value(nControl, (int)dwValue[0]));",),
            "CreateBikeRiderPair": ("CreateEntity(g_pBikePool, (struct EntityTemplate *)pBikeTemplate, rr95_fork_cop_fix_x(pTile->nCenter, nRoadX), 0, pTile)",
                                    "CreateEntity(g_pRiderPool, (struct EntityTemplate *)pRiderTemplate, rr95_fork_cop_fix_x(pTile->nCenter, nRoadX), 0, pTile)"),
            "RenderDialogItem": ("rr95_display_menu_text(pControl->dwCtrlId)", "rr95_ps1_controls_divider(pControl)",
                                 "rr95_wide_menu_control(pControl)"),
            "DrawControlHelpText": ("rr95_display_menu_text(pControl->dwHelpId)", "rr95_display_menu_help_format(pControl)"),
            "DrawTextWithEffects": ("rr95_wide_menu_control(rr95_display_menu_control(hWnd)); if (rr95_display_menu_draw_text(hWnd, hDc, color, pszText)",),
            "LoadLocaleTextLibrary": ("rr95_language_locale_loaded(dwLocale",),
            "IsMetricUnits": ("rr95_units_metric(g_szLocaleMeasurement[0] != '1')",),
            "LoadLocaleLibrary": ("rr95_language_requested_locale(dwLocale)",),
            "InitializeLocaleStringId": ("rr95_language_error_locale(GetThreadLocale())",),
            "LoadLocalizedStrings": ("rr95_language_table_loaded(hModule, nBaseId, ppStrings, *ppBuffer)",),
            "ReleaseGameResources": ("rr95_language_release_tables()",),
            "MainDialogProc": ("rr95_display_menu_control(hWnd)",
                               "rr95_display_menu_key(pControl, nMessage, nKey)",
                               "rr95_display_menu_mouse(pControl, nMessage, nKey, lParam)",
                               "rr95_menu_nav_drop(nMessage, nKey, lParam, g_nDialogCursorDepth)",
                               "ShowErrorMessage(g_szEmpty, \"%s\", rr95_build_version_text());"),
            "CaptureJoystick": ("joySetCapture(hWindow, nJoystick, 10, 0)",),
            "RashRootWndProc": ("if (rr95_race_pause_root(wParam)) break;",
                                "PauseGameLoop(0, \"%s\", rr95_build_version_text());",
                                "rr95_menu_nav_joy_tick(&g_nMenuJoyRepeatX, nHorizontal, 0);",
                                "rr95_menu_nav_joy_tick(&g_nMenuJoyRepeatY, nVertical, 1);",
                                "SendMessage(g_pFocusedDialogItem->hWnd, WM_KEYDOWN, nHorizontal, 0)",
                                "SendMessage(g_pFocusedDialogItem->hWnd, WM_KEYDOWN, nVertical, 0)",
                                "if (!rr95_display_menu_pad_blocked(g_pFocusedDialogItem)) HandleDialogCommand(g_pFocusedDialogItem);"),
            "RestroomOpenSoundMixDialog": ("if (rr95_sound_mix_open(pControl)) return 0; PushDialogCursor();",),
            "StartMusicStream": ("rr95_menu_music_level() * g_aMixerRows[MIXER_ROW_MASTER][MIXER_LEVEL]",
                                 "rr95_music_timer_start(MUSIC_TIMER_MS, MUSIC_TIMER_RESOLUTION, MusicTimerProc)"),
            "UpdateMusicVolume": ("rr95_menu_music_level() * g_aMixerRows[MIXER_ROW_MASTER][MIXER_LEVEL]",),
            "ProcessAudioEvents": ("!g_adwRaceMixLevels[RACE_MIX_EFFECTS_MUTED] || pEvent->nType == 22",
                                   "if (rr95_pedestrian_stream_volume()) PlayAudioStream("),
        })

    def test_music_refill_timer_only_runs_through_the_guard(self):
        owner = X86["CloseMusicStream"][0][0]
        for files in (X86_FILES, X64_FILES):
            text = files[owner]
            self.assertNotIn("timeKillEvent(", text)
            self.assertNotIn("timeSetEvent(", text)
            self.assertEqual(text.count("rr95_music_timer_stop(g_uMusicTimer);"), 3)
            self.assertEqual(text.count("rr95_music_timer_start(MUSIC_TIMER_MS, MUSIC_TIMER_RESOLUTION, MusicTimerProc)"), 2)

    def test_widened_sky_blits_start_at_the_scene_inset(self):
        for readings in (X86, X64):
            body = self.body("DrawHorizonBitmap", readings)
            self.assertEqual(body.count("IDirectDrawSurface_BltFast(g_pBackBufferDDSurface,"), 3)
            self.assertEqual(body.count("rr95_wide_scene_inset(g_dwInsetX)"), 4)
            self.assertIn("rr95_wide_sky_extend(rr95_wide_scene_inset(g_dwInsetX) + nX + rect.right,", body)
            self.assertNotIn("g_dwInsetX +", body.replace("rr95_wide_scene_inset(g_dwInsetX) +", ""))

    def test_controller_vibration_and_taunt_hooks(self):
        expected = {
            "PollInput": ("rr95_ps1_controls_poll(dwInput)",
                          "return rr95_taunt_poll(rr95_ps1_controls_poll(dwInput));", "return rr95_taunt_poll(dwInput);"),
            "HandlePlayerRacerInput": ("rr95_ps1_controls_drive(pBike)",
                                       "rr95_taunt_player(pBike, g_dwInputMask); if ((g_dwInputMask & INPUT_DISMOUNT)"),
            "PauseGameLoop": ("rr95_ps1_controls_pause_abort()", "rr95_vibration_stop()"),
            "InitializeGameTimer": ("rr95_ps1_controls_reset()",),
            "ThrowRiderFromBike": ("rr95_vibration_contact(pBike, 60000, 2000)",),
            "HandleBikeCollisionResponse": ("rr95_vibration_collision(pBike, nDamage, nReason, pOther->dwKind)",),
            "UpdateRacerSteering": ("rr95_vibration_surface(pBike, bSurface)",),
            "ProcessCombatInteraction": ("rr95_vibration_combat(pBike, pVictim)",),
            "RunGameLoop": ("rr95_vibration_stop()",),
            "HandleRaceTransition": ("rr95_vibration_stop()",),
            "BeginControlRebind": ("rr95_display_input_controls() + 12",),
            "EnableControlRebind": ("rr95_display_input_controls() + 12",),
            "UpdateRemoteRider": ("rr95_taunt_remote(pBike, dwInput);",),
            "SelectRacerAnimFrame": ("nYaw = rr95_taunt_yaw(pEntity, pFrame, nYaw);",),
            "MainDialogProc": ("if (rr95_taunt_message(pControl, nMessage, nKey, lParam)) return 0;",),
        }
        self.assert_markers(expected)
        self.assert_markers(expected, X64)

    def test_native_timing_hooks(self):
        expected = {
            "RunGameLoop": ("rr95_native120_loop()", "native120_done: if",
                            "rr95_race_music_fade()", "rr95_wide_race_frame()", "rr95_wide_race_end()"),
            "ProcessActiveEntities": ("rr95_native120_entities()",),
            "CalculateRacerSpeed": ("rr95_native120_delta(pEntity, RR120_SPEED",),
            "AdvanceRacerFrame": ("rr95_native120_forward(pEntity",),
            "UpdateRacerVerticalMotion": ("rr95_native120_vertical(pRacer)",),
            "RenderGameScreen": ("rr95_native120_draw_begin()", "rr95_native120_draw_end()"),
            "DrawHazardActor": ("rr95_native120_hazard_ready(pActorArg)",),
            "ReleaseDeadEntities": ("if (!(((struct Entity *)pNode)->bFlags & 4)) { rr95_native120_forget(pNode);",),
            "HandlePlayerRacerInput": ("rr95_native120_legacy_tick()", "rr95_ps1_controls_drive(pBike)"),
        }
        self.assert_markers(expected)
        self.assert_markers(expected, X64)


if __name__ == "__main__":
    unittest.main()
