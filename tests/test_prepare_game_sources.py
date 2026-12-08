import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from scripts import prepare_game_sources as prepare

PROJECT = Path(__file__).resolve().parent.parent


class ProjectionTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        (self.root / "src/game").mkdir(parents=True)
        (self.root / "src/compat").mkdir()
        (self.root / "cmake").mkdir()
        (self.root / "src/compat/replacement.c").write_text("int Target(int n) { return n; }\n")
        (self.root / "src/compat/math.h").write_text("static inline int Helper(int n) { return n + 1; }\n")
        self.spec = {"inline_header": "math.h", "functions": {"Target": "external", "Helper": "inline"},
                     "implementations": ["src/compat/replacement.c"]}
        self.write_spec()
        self.output = self.root / "build/compiler_sources"

    def write_spec(self):
        (self.root / "src/compat/overrides.json").write_text(json.dumps(self.spec))

    def sources(self, files):
        for name, text in files.items():
            path = self.root / "src/game" / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(text.encode("latin-1"))
        c = [name for name in files if name.upper().endswith(".C")]
        cpp = [name for name in files if name.upper().endswith(".CPP")]
        text = ""
        for variable, names in (("RR95_GAME_C_SOURCES", c), ("RR95_GAME_CXX_SOURCES", cpp)):
            text += f"set({variable}\n"
            text += "".join(f'    "${{RR95_GAME_DIR}}/{name}"\n' for name in names)
            text += ")\n"
        (self.root / "cmake/game_sources.cmake").write_text(text)

    def run_prepare(self):
        return prepare.prepare(self.root, self.output)

    def test_display_adaptations_keep_real_import_bytes(self):
        spec = json.loads((PROJECT / "src/compat/overrides.json").read_text())
        expected = {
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
            "RenderDialogItem": ("rr95_display_menu_text(pControl->dwCtrlId)", "rr95_ps1_controls_divider(pControl)", "rr95_wide_menu_control(pControl)"),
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
        }
        game = PROJECT / "src/game"
        before = {path.relative_to(game).as_posix(): path.read_bytes() for path in game.rglob("*") if path.is_file()}
        prepare.prepare(PROJECT, self.output)
        report = json.loads((self.output / "adaptations.json").read_text())
        for function, markers in expected.items():
            owner = report[function]["owner"]
            with self.subTest(function=function, owner=owner):
                self.assertEqual((game / owner).read_bytes(), before[owner])
                view = (self.output / "views" / owner).read_text()
                for marker in markers:
                    self.assertIn(marker, view)
        for name in expected:
            adaptation = spec["adaptations"][name]
            header = "language_bridge.h" if name in spec["test_function_groups"]["language"] or name == "ReleaseGameResources" else "display_menu_bridge.h"
            headers = [header]
            if name == "IsMetricUnits":
                headers = ["units_bridge.h"]
            if name == "SwitchScreen":
                headers.extend(["skip_intro_bridge.h", "menu_navigation_bridge.h", "gamepad_glyphs_bridge.h", "ps1_controls_bridge.h"])
            if name == "MainDialogProc":
                headers.extend(["menu_navigation_bridge.h", "widescreen_bridge.h", "gamepad_glyphs_bridge.h", "build_info_bridge.h",
                                "taunt_bridge.h", "cd_player_bridge.h"])
            if name in ("BeginControlRebind", "ApplyControlDefaults"):
                headers = ["gamepad_glyphs_bridge.h"]
            if name == "BeginControlRebind":
                headers.extend(["display_menu_bridge.h", "vibration_bridge.h"])
            if name == "RashRootWndProc":
                headers = ["menu_navigation_bridge.h", "display_menu_bridge.h", "race_pause_bridge.h", "build_info_bridge.h", "cd_player_bridge.h"]
            if name == "CaptureJoystick":
                headers = []
            if name in ("OpenMusicStream", "CloseMusicStream", "MusicThreadProc", "PauseMusicStream",
                        "ResumeMusicStream", "SwitchMusicSong"):
                headers = ["hq_music_bridge.h"]
            if name in ("StartMusicStream", "UpdateMusicVolume", "ProcessAudioEvents"):
                headers = ["sound_mix_bridge.h"]
            if name == "StartMusicStream":
                headers.append("hq_music_bridge.h")
            if name == "PlayScreenTransitionVideo":
                headers = ["skip_intro_bridge.h"]
            if name == "GetRacerResponse":
                headers = ["klub_grudge_bridge.h", "rider_aggression_bridge.h"]
            if name == "IntegrateBikeLeanAngle":
                headers = ["lean_fix_bridge.h", "native_120hz_bridge.h"]
            if name == "ProcessJoystickInput":
                headers = ["symmetric_steering_bridge.h"]
            if name == "CreateBikeRiderPair":
                headers = ["fork_cop_fix_bridge.h", "opponents_bridge.h"]
            if name == "LoadBikerFrameTables":
                headers = ["upstream_declarations.h", "punch_shadow_fix_bridge.h"]
            if name in ("DrawDialogMessage", "RenderDialogItem", "DrawTextWithEffects"):
                headers.append("widescreen_bridge.h")
            if name == "DrawDialogMessage":
                headers.append("options_shadow_bridge.h")
            if name == "RenderDialogItem":
                headers.append("ps1_controls_bridge.h")
            if name == "DrawDialogText":
                headers = ["widescreen_bridge.h", "menu_help_shadow_bridge.h", "display_menu_bridge.h"]
            if name == "PlayVideoClip":
                headers = ["video_bridge.h"]
            self.assertEqual(adaptation["headers"], headers)
            self.assertTrue(all(edit["count"] == (2 if (name == "DrawDialogText" and
                                edit["old"].startswith("IDirectDrawSurface_ReleaseDC")) or edit["old"] == "pTile->nCenter + nRoadX" else 1)
                                for edit in adaptation["edits"]))
            self.assertTrue(all(edit["old"].count("\n") == edit["new"].count("\n")
                                for edit in adaptation["edits"]))

    def test_music_refill_timer_only_runs_through_the_guard(self):
        prepare.prepare(PROJECT, self.output)
        report = json.loads((self.output / "adaptations.json").read_text())
        view = (self.output / "views" / report["CloseMusicStream"]["owner"]).read_text()
        self.assertNotIn("timeKillEvent(", view)
        self.assertNotIn("timeSetEvent(", view)
        self.assertEqual(view.count("rr95_music_timer_stop(g_uMusicTimer);"), 3)
        self.assertEqual(view.count("rr95_music_timer_start(MUSIC_TIMER_MS, MUSIC_TIMER_RESOLUTION, MusicTimerProc)"), 2)

    def test_widened_sky_blits_start_at_the_scene_inset(self):
        prepare.prepare(PROJECT, self.output)
        report = json.loads((self.output / "adaptations.json").read_text())
        view = (self.output / "views" / report["DrawHorizonBitmap"]["owner"]).read_text()
        start = view.index("void __fastcall DrawHorizonBitmap(")
        body = view[start:view.index("\n}\n", start)]
        blits = body.count("IDirectDrawSurface_BltFast(g_pBackBufferDDSurface,")
        self.assertEqual(blits, 3)
        self.assertEqual(body.count("rr95_wide_scene_inset(g_dwInsetX)"), 4)
        self.assertIn("rr95_wide_sky_extend(rr95_wide_scene_inset(g_dwInsetX) + nX + rect.right,", body)
        self.assertNotIn("g_dwInsetX +", body.replace("rr95_wide_scene_inset(g_dwInsetX) +", ""))

    def test_playstation_hooks_leave_game_bytes_unchanged(self):
        game = PROJECT / "src/game"
        before = {path: path.read_bytes() for path in game.rglob("*") if path.is_file()}
        prepare.prepare(PROJECT, self.output)
        report = json.loads((self.output / "adaptations.json").read_text())
        expected = {
            "PollInput": "rr95_ps1_controls_poll(dwInput)",
            "HandlePlayerRacerInput": "rr95_ps1_controls_drive(pBike)",
            "PauseGameLoop": "rr95_ps1_controls_pause_abort()",
            "InitializeGameTimer": "rr95_ps1_controls_reset()",
        }
        for name, marker in expected.items():
            with self.subTest(function=name):
                owner = report[name]["owner"]
                self.assertIn(marker, (self.output / "views" / owner).read_text())
        self.assertEqual(before, {path: path.read_bytes() for path in before})

    def test_vibration_hooks_leave_game_bytes_unchanged(self):
        game = PROJECT / "src/game"
        before = {path: path.read_bytes() for path in game.rglob("*") if path.is_file()}
        prepare.prepare(PROJECT, self.output)
        report = json.loads((self.output / "adaptations.json").read_text())
        expected = {
            "ThrowRiderFromBike": "rr95_vibration_contact(pBike, 60000, 2000)",
            "HandleBikeCollisionResponse": "rr95_vibration_collision(pBike, nDamage, nReason, pOther->dwKind)",
            "UpdateRacerSteering": "rr95_vibration_surface(pBike, bSurface)",
            "ProcessCombatInteraction": "rr95_vibration_combat(pBike, pVictim)",
            "PauseGameLoop": "rr95_vibration_stop()",
            "RunGameLoop": "rr95_vibration_stop()",
            "HandleRaceTransition": "rr95_vibration_stop()",
            "BeginControlRebind": "rr95_display_input_controls() + 12",
            "EnableControlRebind": "rr95_display_input_controls() + 12",
        }
        for name, marker in expected.items():
            with self.subTest(function=name):
                view = (self.output / "views" / report[name]["owner"]).read_text()
                definition = next(item for item in prepare.definitions(view) if item["name"] == name)
                self.assertIn(marker, view[definition["body"]:definition["end"]])
        self.assertEqual(before, {path: path.read_bytes() for path in before})

    def test_taunt_hooks_leave_game_bytes_unchanged(self):
        game = PROJECT / "src/game"
        before = {path: path.read_bytes() for path in game.rglob("*") if path.is_file()}
        prepare.prepare(PROJECT, self.output)
        report = json.loads((self.output / "adaptations.json").read_text())
        expected = {
            "PollInput": ("return rr95_taunt_poll(rr95_ps1_controls_poll(dwInput));", "return rr95_taunt_poll(dwInput);"),
            "HandlePlayerRacerInput": ("rr95_taunt_player(pBike, g_dwInputMask); if ((g_dwInputMask & INPUT_DISMOUNT)",),
            "UpdateRemoteRider": ("rr95_taunt_remote(pBike, dwInput);",),
            "SelectRacerAnimFrame": ("nYaw = rr95_taunt_yaw(pEntity, pFrame, nYaw);",),
            "MainDialogProc": ("if (rr95_taunt_message(pControl, nMessage, nKey, lParam)) return 0;",),
        }
        for name, markers in expected.items():
            with self.subTest(function=name):
                view = (self.output / "views" / report[name]["owner"]).read_text()
                definition = next(item for item in prepare.definitions(view) if item["name"] == name)
                for marker in markers:
                    self.assertIn(marker, view[definition["body"]:definition["end"]])
        self.assertEqual(before, {path: path.read_bytes() for path in before})

    def test_native_timing_hooks_keep_import_and_existing_features(self):
        game = PROJECT / "src/game"
        before = {path: path.read_bytes() for path in game.rglob("*") if path.is_file()}
        prepare.prepare(PROJECT, self.output)
        report = json.loads((self.output / "adaptations.json").read_text())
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
        for name, markers in expected.items():
            with self.subTest(function=name):
                view = (self.output / "views" / report[name]["owner"]).read_text()
                for marker in markers:
                    self.assertIn(marker, view)
                self.assertIn("native_120hz_bridge.h", report[name]["headers"])
        self.assertEqual(before, {path: path.read_bytes() for path in before})
        group = json.loads((PROJECT / "src/compat/overrides.json").read_text())["test_function_groups"]["native_timing"]
        found = set()
        for view in (self.output / "test_views_native_timing").rglob("*.C"):
            names = {item["name"] for item in prepare.definitions(view.read_text())}
            self.assertLessEqual(names, set(group))
            found.update(names)
        self.assertEqual(found, set(group))

    def test_behavior_groups_remain_separate_and_follow_joins(self):
        self.spec["test_functions"] = ["Keeper"]
        self.spec["test_function_groups"] = {"language": ["Locale"]}
        self.write_spec()
        text = ("int Target(int n) { return n; }\n"
                "static inline int Helper(int n) { return n; }\n"
                "int Keeper(void) { return 1; }\n"
                "int Locale(void) { return 2; }\n")
        for name in ("first.C", "joined.C"):
            self.sources({name: text})
            self.run_prepare()
            ordinary = (self.output / "test_views" / name).read_text()
            language = (self.output / "test_views_language" / name).read_text()
            self.assertEqual([d["name"] for d in prepare.definitions(ordinary)], ["Keeper"])
            self.assertEqual([d["name"] for d in prepare.definitions(language)], ["Locale"])
            self.assertIn("set(RR95_LANGUAGE_TEST_SOURCES", (self.output / "sources.cmake").read_text())
        self.spec["test_function_groups"] = {"language": ["Missing"]}
        self.write_spec()
        with self.assertRaisesRegex(prepare.PreparationFailure, "missing behavior"):
            self.run_prepare()

    def test_overrides_leave_import_untouched(self):
        text = ('// Documentation before the signature.\n'
                '__declspec(naked) int __fastcall Target(int n) { __asm { mov eax, n } }\n'
                'static __inline int Helper(int n) { __asm mov eax, n }\n'
                'int Keeper(void) { return Target(Helper(1)); }\n')
        self.sources({"SEGUPDATE.C": text, "other.C": "int other;\n"})
        owners = self.run_prepare()
        self.assertEqual(owners, {"Target": "SEGUPDATE.C", "Helper": "SEGUPDATE.C"})
        self.assertEqual((self.root / "src/game/SEGUPDATE.C").read_bytes(), text.encode())
        view = (self.output / "views/SEGUPDATE.C").read_text()
        self.assertIn('#include "math.h"', view)
        self.assertIn('#line 1 "', view)
        self.assertIn("int __fastcall Target(int n)", view)
        self.assertIn("return Target(Helper(1));", view)
        self.assertNotIn("__asm", prepare.mask_non_code(view))
        self.assertNotIn("naked", prepare.mask_non_code(view))
        self.assertFalse((self.output / "views/other.C").exists())

    def test_join_moves_owners_not_port_implementations(self):
        moved = "int Target(int n) { return n; }\n"
        helper = "static inline int Helper(int n) { return n; }\n"
        self.sources({"SEGUPDATE.C": moved, "SEGRING.C": helper + "int ring;\n"})
        self.run_prepare()
        implementation = (self.root / "src/compat/replacement.c").read_bytes()
        (self.root / "src/game/SEGUPDATE.C").unlink()
        self.sources({"SEGRING.C": helper + "int joined_global;\n" + moved})
        owners = self.run_prepare()
        self.assertEqual(set(owners.values()), {"SEGRING.C"})
        cmake = (self.output / "sources.cmake").read_text()
        self.assertNotIn("SEGUPDATE.C", cmake)
        self.assertEqual((self.root / "src/compat/replacement.c").read_bytes(), implementation)

    def test_prototypes_calls_strings_comments_macros_and_nested_braces(self):
        text = r'''#define OLD_BODY { __asm mov eax, eax } \
    + 1
// int Target(int n) { return 0; }
/* int Helper(int n) { return 0; } */
const char *label = "Target(0) { } \\\"";
int Target(int);
static inline int Helper(int);
int Other(void) { return Target(1); }
int Target(int n)
{
    if (n) { n = 2; }
    return n;
}
static inline int Helper(int n) { char c = '}'; return n + c; }
'''
        self.sources({"owner.C": text})
        self.run_prepare()
        view = (self.output / "views/owner.C").read_text()
        self.assertIn("return Target(1);", view)
        self.assertEqual(len(prepare.definitions(text, self.spec["functions"])), 2)
        self.assertEqual(view.count("\n") - 2, text.count("\n"))

    def test_multiline_signatures_and_function_pointer_parameter(self):
        text = ("__declspec(naked)\nint __fastcall\nTarget(\n int n, int (*callback)(int)\n)\n"
                "{ return callback(n); }\nstatic __inline int Helper(int n) { return n; }\n")
        self.sources({"owner.C": text})
        self.run_prepare()
        view = (self.output / "views/owner.C").read_text()
        self.assertIn("int (*callback)(int)", view)
        self.assertNotIn("return callback", view)

    def test_latin1_source_bytes_preserved(self):
        text = '// notice: \xe9\r\nint Target(int n) { return n; }\r\nstatic inline int Helper(int n) { return n; }\r\n'
        self.sources({"owner.C": text})
        self.run_prepare()
        view = (self.output / "views/owner.C").read_bytes()
        self.assertIn(b"// notice: \xe9\r\n", view)
        self.assertEqual((self.root / "src/game/owner.C").read_bytes(), text.encode("latin-1"))

    def test_missing_duplicate_and_unhandled_assembly_fail_before_emission(self):
        cases = [
            {"owner.C": "int Target(int n) { return n; }\n"},
            {"a.C": "int Target(int n) { return n; }\nstatic inline int Helper(int n) { return n; }\n",
             "b.C": "int Target(int n) { return n; }\n"},
            {"owner.C": "int Target(int n) { return n; }\nstatic inline int Helper(int n) { return n; }\n"
                        "int Extra(void) { __asm mov eax, 1 }\n"},
        ]
        for files in cases:
            with self.subTest(files=files):
                self.sources(files)
                with self.assertRaises(prepare.PreparationFailure):
                    self.run_prepare()
                self.assertFalse(self.output.exists())

    def test_only_active_manifest_units_are_scanned(self):
        self.sources({"owner.C": "int Target(int n) { return n; }\nstatic inline int Helper(int n) { return n; }\n"})
        (self.root / "src/game/excluded.CPP").write_text("int Extra(void) { __asm mov eax, 1 }\n")
        self.run_prepare()

    def test_projections_cannot_write_to_import(self):
        with self.assertRaisesRegex(prepare.PreparationFailure, "outside"):
            prepare.prepare(self.root, self.root / "src/game/generated")

    def test_malformed_source_and_manifest_fail_closed(self):
        for text in ('int Target(void) {', '/* missing end', 'const char *s = "unterminated'):
            with self.subTest(text=text), self.assertRaises(prepare.PreparationFailure):
                prepare.definitions(text, {"Target"})
        (self.root / "cmake/game_sources.cmake").write_text('set(RR95_GAME_C_SOURCES "unexpected.C")\n')
        with self.assertRaises(prepare.PreparationFailure):
            self.run_prepare()

    def test_behavior_views_keep_exact_bodies_and_follow_joins(self):
        self.spec["test_functions"] = ["Keeper"]
        self.write_spec()
        text = ("int Target(int n) { return n; }\nstatic inline int Helper(int n) { return n; }\n"
                "int Missing(void);\nint Unwanted(void) { return Missing(); }\n"
                "int Keeper(void) { return Target(Helper(1)); }\n")
        self.sources({"SEGUPDATE.C": text})
        self.run_prepare()
        view = (self.output / "test_views/SEGUPDATE.C").read_text()
        self.assertEqual([d["name"] for d in prepare.definitions(view)], ["Keeper"])
        self.assertIn("int Keeper(void) { return Target(Helper(1)); }", view)
        self.assertIn('#include "math.h"', view)
        self.assertEqual((self.root / "src/game/SEGUPDATE.C").read_bytes(), text.encode())
        (self.root / "src/game/SEGUPDATE.C").unlink()
        self.sources({"SEGRING.C": "int joined_global;\n" + text})
        self.run_prepare()
        self.assertIn("return Target(Helper(1));", (self.output / "test_views/SEGRING.C").read_text())
        self.assertNotIn("SEGUPDATE.C", (self.output / "sources.cmake").read_text())
        self.assertFalse((self.output / "views/SEGUPDATE.C").exists())
        self.assertFalse((self.output / "test_views/SEGUPDATE.C").exists())

    def test_stale_views_removed_without_touching_other_output(self):
        moved = "int Target(int n) { return n; }\nstatic inline int Helper(int n) { return n; }\n"
        self.sources({"nested/OLD.C": moved, "KEEP.C": "int keep;\n"})
        self.run_prepare()
        self.assertTrue((self.output / "views/nested/OLD.C").is_file())
        unrelated = self.output / "notes.txt"
        unrelated.write_text("unrelated build output")
        (self.root / "src/game/nested/OLD.C").unlink()
        self.sources({"KEEP.C": "int keep;\n" + moved})
        self.run_prepare()
        self.assertTrue((self.output / "views/KEEP.C").is_file())
        self.assertFalse((self.output / "views/nested").exists())
        self.assertEqual(unrelated.read_text(), "unrelated build output")

    def test_behavior_view_missing_or_duplicate_function_refused(self):
        base = "int Target(int n) { return n; }\nstatic inline int Helper(int n) { return n; }\n"
        self.spec["test_functions"] = ["Keeper"]
        self.write_spec()
        self.sources({"owner.C": base})
        with self.assertRaisesRegex(prepare.PreparationFailure, "missing behavior"):
            self.run_prepare()
        self.sources({"owner.C": base + "int Keeper(void) { return 1; }\n",
                      "other.C": "int Keeper(void) { return 2; }\n"})
        with self.assertRaisesRegex(prepare.PreparationFailure, "duplicate behavior"):
            self.run_prepare()
        self.assertFalse(self.output.exists())

    def configure_adaptation(self, name="Adjusted", old="return n;", new="return n + 1;", count=1):
        (self.root / "src/compat/adapt.h").write_text("/* private adaptation context */\n")
        self.spec["adaptations"] = {name: {"headers": ["adapt.h"],
                                          "edits": [{"old": old, "new": new, "count": count}]}}
        self.write_spec()

    def test_adaptations_are_function_scoped_and_leave_import_untouched(self):
        self.configure_adaptation()
        text = ("int Target(int n) { return n; }\nstatic inline int Helper(int n) { return n; }\n"
                'int Adjusted(int n) { const char *s = "return n;"; (void)s; /* return n; */ return n; }\n'
                "int Untouched(int n) { return n; }\n")
        self.sources({"owner.C": text})
        owners = self.run_prepare()
        view = (self.output / "views/owner.C").read_text()
        self.assertEqual(set(owners), {"Target", "Helper"})
        self.assertIn('#include "adapt.h"', view)
        self.assertIn("/* return n; */ return n + 1;", view)
        self.assertIn('"return n;"', view)
        self.assertIn("int Untouched(int n) { return n; }", view)
        self.assertEqual((self.root / "src/game/owner.C").read_bytes(), text.encode())
        report = json.loads((self.output / "adaptations.json").read_text())
        self.assertEqual(report["Adjusted"]["owner"], "owner.C")
        self.assertEqual(view.count("\n") - 3, text.count("\n"))

    def test_adaptation_owners_follow_joins_and_are_separate_from_overrides(self):
        self.configure_adaptation()
        base = "int Target(int n) { return n; }\nstatic inline int Helper(int n) { return n; }\n"
        adjusted = "int Adjusted(int n) { return n; }\n"
        self.sources({"owner.C": base, "SEGUPDATE.C": adjusted})
        self.run_prepare()
        cmake = (self.output / "sources.cmake").read_text()
        overrides = cmake.split("set(RR95_OVERRIDE_OWNER_SOURCES\n", 1)[1].split(")", 1)[0]
        self.assertNotIn("SEGUPDATE.C", overrides)
        adaptations = cmake.split("set(RR95_ADAPTATION_OWNER_SOURCES\n", 1)[1].split(")", 1)[0]
        self.assertIn("SEGUPDATE.C", adaptations)
        (self.root / "src/game/SEGUPDATE.C").unlink()
        self.sources({"owner.C": base, "SEGRING.C": "int joined_global;\n" + adjusted})
        self.run_prepare()
        self.assertNotIn("SEGUPDATE.C", (self.output / "sources.cmake").read_text())
        self.assertIn("return n + 1;", (self.output / "views/SEGRING.C").read_text())
        self.assertEqual(json.loads((self.output / "adaptations.json").read_text())["Adjusted"]["owner"], "SEGRING.C")

    def test_adaptations_missing_duplicate_or_drifted_fail_before_emission(self):
        base = "int Target(int n) { return n; }\nstatic inline int Helper(int n) { return n; }\n"
        cases = [
            {"owner.C": base},
            {"owner.C": base + "int Adjusted(int n) { return n; }\n",
             "other.C": "int Adjusted(int n) { return n; }\n"},
            {"owner.C": base + "int Adjusted(int n) { return n + 2; }\n"},
            {"owner.C": base + "int Adjusted(int n) { if (n) return n; return n; }\n"},
        ]
        self.configure_adaptation()
        for files in cases:
            with self.subTest(files=files):
                self.sources(files)
                with self.assertRaises(prepare.PreparationFailure):
                    self.run_prepare()
                self.assertFalse(self.output.exists())

    def test_adaptations_do_not_match_identifier_substrings_or_macro_bodies(self):
        self.configure_adaptation(old="n", new="value", count=1)
        text = ("int Target(int n) { return n; }\nstatic inline int Helper(int n) { return n; }\n"
                "int Adjusted(int n) {\n#define EXAMPLE n\n int another_n = 0; return n + another_n; }\n")
        self.sources({"owner.C": text})
        self.run_prepare()
        view = (self.output / "views/owner.C").read_text()
        self.assertIn("int Adjusted(int n)", view)
        self.assertIn("#define EXAMPLE n", view)
        self.assertIn("return value + another_n;", view)

    def test_adaptation_latin1_and_crlf_are_preserved(self):
        self.configure_adaptation(old="return\n n;", new="return\n n + 1;")
        text = ("// notice: \xe9\r\nint Target(int n) { return n; }\r\n"
                "static inline int Helper(int n) { return n; }\r\nint Adjusted(int n) { return\r\n n; }\r\n")
        self.sources({"owner.C": text})
        self.run_prepare()
        view = (self.output / "views/owner.C").read_bytes()
        self.assertIn(b"// notice: \xe9\r\n", view)
        self.assertIn(b"return\r\n n + 1; }\r\n", view)
        self.assertEqual((self.root / "src/game/owner.C").read_bytes(), text.encode("latin-1"))

    def test_invalid_adaptation_specifications_fail_before_emission(self):
        cases = [
            {"headers": ["../adapt.h"], "edits": [{"old": "n", "new": "m", "count": 1}]},
            {"headers": ["missing.h"], "edits": [{"old": "n", "new": "m", "count": 1}]},
            {"headers": [], "edits": [{"old": "n", "new": "m", "count": 0}]},
            {"headers": [], "edits": [{"old": "n", "new": "m", "count": True}]},
            {"headers": [], "edits": [{"old": "", "new": "m", "count": 1}]},
            {"headers": [], "edits": [{"old": "n", "new": "m\n", "count": 1}]},
            {"headers": [], "edits": []},
        ]
        for adaptation in cases:
            with self.subTest(adaptation=adaptation):
                self.spec["adaptations"] = {"Adjusted": adaptation}
                self.write_spec()
                with self.assertRaises(prepare.PreparationFailure):
                    self.run_prepare()
                self.assertFalse(self.output.exists())
        self.configure_adaptation(name="Target")
        with self.assertRaisesRegex(prepare.PreparationFailure, "overlapping"):
            self.run_prepare()

    def test_duplicate_registry_keys_fail_before_emission(self):
        self.configure_adaptation()
        text = (self.root / "src/compat/overrides.json").read_text()
        entry = text[text.index('"Adjusted": '):]
        entry = entry[:entry.index("}]}") + 3]
        (self.root / "src/compat/overrides.json").write_text(text.replace(entry, entry + ", " + entry, 1))
        with self.assertRaisesRegex(prepare.PreparationFailure, "duplicate keys"):
            self.run_prepare()
        self.assertFalse(self.output.exists())

    def test_behavior_views_use_adapted_bodies_and_keep_their_context(self):
        self.configure_adaptation()
        self.spec["test_functions"] = ["Adjusted"]
        self.write_spec()
        self.sources({"owner.C": "int Target(int n) { return n; }\nstatic inline int Helper(int n) { return n; }\n"
                                "int Adjusted(int n) { return n; }\nint Other(void) { return 0; }\n"})
        self.run_prepare()
        view = (self.output / "test_views/owner.C").read_text()
        self.assertEqual([d["name"] for d in prepare.definitions(view)], ["Adjusted"])
        self.assertIn('#include "adapt.h"', view)
        self.assertIn("return n + 1;", view)

    def test_context_edits_leave_function_bodies_and_comments_intact(self):
        self.configure_adaptation()
        adaptation = self.spec["adaptations"]["Adjusted"]
        adaptation["edits"] = []
        adaptation["context_edits"] = [{"old": "int Legacy(int);", "new": "", "count": 1}]
        self.write_spec()
        text = ("/* int Legacy(int); */\nint Legacy(int);\n"
                "int Target(int n) { return n; }\nstatic inline int Helper(int n) { return n; }\n"
                "int Adjusted(int n) { int Legacy(int); return n; }\n")
        self.sources({"owner.C": text})
        self.run_prepare()
        view = (self.output / "views/owner.C").read_text()
        self.assertIn("/* int Legacy(int); */", view)
        self.assertIn("int Adjusted(int n) { int Legacy(int); return n; }", view)
        self.assertEqual(view.count("int Legacy(int);"), 2)
        self.assertEqual((self.root / "src/game/owner.C").read_bytes(), text.encode())
        (self.root / "src/game/owner.C").unlink()
        self.sources({"joined.C": "int joined;\n" + text})
        self.run_prepare()
        self.assertEqual(json.loads((self.output / "adaptations.json").read_text())["Adjusted"]["owner"], "joined.C")

    def test_header_only_adaptations_preserve_exact_functions(self):
        self.configure_adaptation()
        self.spec["adaptations"]["Adjusted"]["edits"] = []
        self.write_spec()
        body = "int Adjusted(int n) { return n; }"
        self.sources({"owner.C": "int Target(int n) { return n; }\nstatic inline int Helper(int n) { return n; }\n" + body})
        self.run_prepare()
        self.assertIn(body, (self.output / "views/owner.C").read_text())

    def test_jpeg_compilation_context_follows_includes_not_filenames(self):
        self.sources({
            "owner.C": "int Target(int n) { return n; }\nstatic inline int Helper(int n) { return n; }\n",
            "joined.C": '#include "jpeg/jpeglib.h"\nint consumer;\n',
            "library.C": '#include "jinclude.h"\nint library;\n',
            "fake.C": '/*\n#include "jinclude.h"\n*/\n#define NOT_INCLUDE \\\n#include "jinclude.h"\n'
                      'const char *s = "#include jpeglib.h";\n',
        })
        self.run_prepare()
        cmake = (self.output / "sources.cmake").read_text()
        jpeg = cmake.split("set(RR95_JPEG_C_SOURCES\n", 1)[1].split(")", 1)[0]
        library = cmake.split("set(RR95_JPEG_LIBRARY_C_SOURCES\n", 1)[1].split(")", 1)[0]
        self.assertIn("joined.C", jpeg)
        self.assertIn("library.C", jpeg)
        self.assertNotIn("fake.C", jpeg)
        self.assertIn("library.C", library)
        self.assertNotIn("joined.C", library)
        self.assertEqual(cmake.count("COMPILE_DEFINITIONS RR95_JPEG_ABI=1"), 2)

    def test_generated_view_compiles(self):
        paths = PROJECT / ".tools/paths.json"
        if not paths.is_file():
            self.skipTest("project-local toolchain not installed")
        mingw = Path(json.loads(paths.read_text())["mingw_root"])
        self.configure_adaptation()
        self.sources({"owner.C": "int Target(int n) { return n; }\nstatic inline int Helper(int n) { return n; }\n"
                               "int Keeper(void) { return Target(Helper(1)); }\nint Adjusted(int n) { return n; }\n"})
        self.run_prepare()
        environment = os.environ.copy()
        environment["PATH"] = str(mingw / "bin") + os.pathsep + environment.get("PATH", "")
        result = subprocess.run([str(mingw / "bin/gcc.exe"), "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror",
                                 "-I", str(self.root / "src/compat"), "-c", str(self.output / "views/owner.C"),
                                 "-o", str(self.output / "view.o")], capture_output=True, env=environment)
        self.assertEqual(result.returncode, 0, result.stderr.decode(errors="replace"))


if __name__ == "__main__":
    unittest.main()
