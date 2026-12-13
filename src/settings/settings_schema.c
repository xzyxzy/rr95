#include "settings_schema.h"

#include <string.h>

static const char *const window_words[] = {"windowed", "borderless"};
static const char *const video_words[] = {"off", "small", "full"};
static const char *const quality_words[] = {"standard", "hi_res", "hi_res_upscaled"};
static const char *const showroom_words[] = {"original", "restored", "upscaled"};
static const char *const dash_words[] = {"full", "mini", "off"};
static const char *const chat_words[] = {"off", "small", "large"};
static const char *const cloud_words[] = {"original", "moving", "3do"};
static const char *const sky_words[] = {"flat", "saturn"};
static const char *const sky_filter_words[] = {"smooth", "crisp"};
static const char *const race_height_words[] = {"480p", "540p", "720p", "1080p"};
static const char *const race_picture_words[] = {"crisp", "smooth"};
static const char *const bike_shadow_words[] = {"solid", "3do"};
static const char *const inset_shape_words[] = {"classic", "wide"};
static const char *const distance_haze_words[] = {"off", "3do"};
static const char *const draw_distance_words[] = {"normal", "high", "very_high"};
static const char *const bike_color_words[] = {"original", "fixed", "saturn"};
static const char *const cop_words[] = {"normal", "more", "lots", "off"};
static const char *const cop_aggression_words[] = {"calm", "normal", "mean"};
static const char *const aggression_words[] = {"calm", "normal", "mean", "none"};
static const char *const bike_menu_order_words[] = {"original", "left_to_right", "right_to_left"};
static const char *const rev_words[] = {"off", "on", "all"};
static const char *const achievement_words[] = {"on", "quiet", "off"};
static const char *const race_music_words[] = {"pc_midi", "3do", "band", "ps1"};
static const char *const siren_words[] = {"pc", "3do"};
static const char *const odometer_words[] = {"ridden", "remaining"};
static const char *const cd_player_words[] = {"off", "popup", "always"};
static const char *const cd_order_words[] = {"normal", "shuffle_disc", "shuffle_all"};
static const char *const course_map_words[] = {"off", "whole_course", "this_race"};
static const char *const unit_words[] = {"auto", "metric", "imperial"};
#ifdef RR95_PORTABLE_GDI
static const char *const menu_font_words[] = {"shareable", "windows"};
#endif
static const char *const language_words[] = {"auto", "english", "german", "french", "italian", "spanish", "finnish"};

const char *const rr_schema_header[] = {
    "; Road Rash settings for rr95. Edit this file while the game is closed.",
    "; Switches take true or false (yes/no, on/off and 1/0 work too). Other settings",
    "; take a number or one of the words listed beside them.",
    NULL,
};

const RRSchemaSection rr_schema_sections[] = {
    {"Game files", "; Where your Road Rash files are. rr95 finds them and keeps the folder here."},
    {"Display", NULL},
    {"Race", NULL},
    {"Multiplayer", "; chat_f1 to chat_f8 appear once you set the quick chat lines in the game."},
    {"Player", "; name appears once you enter it in the game."},
    {"Music", "; The jukebox group and track the game played last."},
    {"Sound", "; Sound Mix levels (0 to 100) and independent mutes."},
    {"Language", "; Automatic follows the system language, with English as the fallback."},
    {"Features", "; Optional rr95 features. Turn a switch off to restore the original behavior."},
    {"Saved by the game, do not edit", "; Control bindings, mixer levels and anything rr95 has no name for yet."},
};
const size_t rr_schema_section_count = sizeof rr_schema_sections / sizeof rr_schema_sections[0];

#define FLAG(section, key, value) {section, key, value, RR_FIELD_FLAG, 1, 0, 1, NULL, NULL}
#define TEXT(section, key, value, bytes, note) {section, key, value, RR_FIELD_TEXT, bytes, 0, 0, NULL, note}

const RRSchemaField rr_schema_fields[] = {
    TEXT(0, "data_folder", "Path", 256, NULL),
    FLAG(1, "high_res_races", "HiRes"),
    {1, "race_height", "RR95RaceHeight", RR_FIELD_CHOICE, 4, 0, 3, race_height_words, "480p, 540p, 720p, 1080p"},
    {1, "window_mode", "RR95WindowMode", RR_FIELD_CHOICE, 4, 0, 1, window_words, "windowed, borderless"},
    {1, "window_width", "RR95WindowWidth", RR_FIELD_NUMBER, 4, 320, 16384, NULL, "window client width"},
    {1, "window_height", "RR95WindowHeight", RR_FIELD_NUMBER, 4, 240, 16384, NULL, "window client height"},
    {1, "window_x", "RR95WindowX", RR_FIELD_NUMBER, 4, -32768, 32767, NULL, "where the window was left"},
    {1, "window_y", "RR95WindowY", RR_FIELD_NUMBER, 4, -32768, 32767, NULL, "where the window was left"},
    FLAG(1, "window_maximized", "RR95WindowMaximized"),
    {1, "fullscreen_monitor", "RR95Monitor", RR_FIELD_NUMBER, 4, 0, 255, NULL, "0: primary; --list-monitors shows other numbers"},
    {1, "frame_limit", "RR95FrameLimit", RR_FIELD_NUMBER, 4, 30, 120, NULL, "30 or 60: original 60 Hz; 120: native 120 Hz"},
    FLAG(1, "vsync", "RR95Vsync"),
    FLAG(1, "integer_scaling", "RR95IntegerScaling"),
    {1, "race_picture", "RR95RacePicture", RR_FIELD_CHOICE, 4, 0, 1, race_picture_words, "crisp, smooth"},
    FLAG(1, "widescreen", "RR95Widescreen"),
    {1, "clouds", "RR95Clouds", RR_FIELD_CHOICE, 4, 0, 2, cloud_words, "original, moving, 3do"},
    {1, "sky", "RR95Sky", RR_FIELD_CHOICE, 4, 0, 1, sky_words, "flat, saturn"},
    {1, "sky_filter", "RR95SkyFilter", RR_FIELD_CHOICE, 4, 0, 1, sky_filter_words, "smooth, crisp"},
    {1, "bike_shadows", "RR95BikeShadows", RR_FIELD_CHOICE, 4, 0, 1, bike_shadow_words, "solid, 3do"},
    {1, "distance_haze", "RR95DistanceHaze", RR_FIELD_CHOICE, 4, 0, 1, distance_haze_words, "off, 3do"},
    FLAG(1, "inset_view", "Inset"),
    {1, "inset_shape", "RR95InsetShape", RR_FIELD_CHOICE, 4, 0, 1, inset_shape_words, "classic, wide"},
    FLAG(1, "high_res_bikers", "HiResBikers"),
    FLAG(1, "high_res_cars", "HiResCars"),
    FLAG(1, "alternate_artwork", "AlternateArtwork"),
    {1, "videos", "VideoMode", RR_FIELD_CHOICE, 4, 0, 2, video_words, "off, small, full"},
    {1, "video_quality", "RR95VideoQuality", RR_FIELD_CHOICE, 4, 0, 2, quality_words, "standard, hi_res, hi_res_upscaled"},
    {1, "showroom_quality", "RR95ShowroomQuality", RR_FIELD_CHOICE, 4, 0, 2, showroom_words, "original, restored, upscaled"},
#ifdef RR95_PORTABLE_GDI
    {1, "menu_fonts", "RR95MenuFonts", RR_FIELD_CHOICE, 4, 0, 1, menu_font_words,
     "shareable, windows (where rr95 draws menu text itself)"},
#endif
    {2, "dashboard", "MiniDash", RR_FIELD_CHOICE, 1, 0, 2, dash_words, "full, mini, off"},
    FLAG(2, "opponent_list", "OpponentList"),
    {2, "chat", "ChatState", RR_FIELD_CHOICE, 1, 0, 2, chat_words, "off, small, large"},
    {2, "opponents", "RR95Opponents", RR_FIELD_NUMBER, 4, 0, 250, NULL, "computer riders, 0 to 250; 14 is the original"},
    {2, "start_position", "RR95StartPosition", RR_FIELD_NUMBER, 4, 0, 251, NULL, "0: original grid, or your place from 1 to opponents + 1"},
    {2, "cop_frequency", "RR95CopFrequency", RR_FIELD_CHOICE, 4, 0, 3, cop_words, "off, normal, more, lots"},
    {2, "cop_aggression", "RR95CopAggression", RR_FIELD_CHOICE, 4, 0, 2, cop_aggression_words, "calm, normal, mean"},
    {2, "rider_aggression", "RR95RiderAggression", RR_FIELD_CHOICE, 4, 0, 3, aggression_words, "none, calm, normal, mean"},
    FLAG(3, "check_dialup", "CheckDialup"),
    TEXT(3, "lan_address", "RR95LanAddress", 16, "auto, or this PC's IPv4 address to use for LAN races"),
    TEXT(3, "chat_f1", "ChatF1", 60, NULL),
    TEXT(3, "chat_f2", "ChatF2", 60, NULL),
    TEXT(3, "chat_f3", "ChatF3", 60, NULL),
    TEXT(3, "chat_f4", "ChatF4", 60, NULL),
    TEXT(3, "chat_f5", "ChatF5", 60, NULL),
    TEXT(3, "chat_f6", "ChatF6", 60, NULL),
    TEXT(3, "chat_f7", "ChatF7", 60, NULL),
    TEXT(3, "chat_f8", "ChatF8", 60, NULL),
    TEXT(4, "name", "Name", 20, "up to 19 characters"),
    TEXT(4, "rider_livery", "RR95RiderLivery", 160, "the colors from Options > Gameplay > Custom Rider"),
    TEXT(4, "livery_1", "RR95Livery1", 160, NULL),
    TEXT(4, "livery_2", "RR95Livery2", 160, NULL),
    TEXT(4, "livery_3", "RR95Livery3", 160, NULL),
    TEXT(4, "livery_4", "RR95Livery4", 160, NULL),
    TEXT(4, "livery_5", "RR95Livery5", 160, NULL),
    TEXT(4, "livery_6", "RR95Livery6", 160, NULL),
    TEXT(4, "livery_7", "RR95Livery7", 160, NULL),
    TEXT(4, "livery_8", "RR95Livery8", 160, NULL),
    {5, "race_music", "RR95RaceMusicSource", RR_FIELD_CHOICE, 4, 0, 3, race_music_words, "pc_midi, 3do, ps1, band"},
    {5, "group", "Group", RR_FIELD_NUMBER, 4, 0, 5, NULL, "0 to 5"},
    {5, "track", "Track", RR_FIELD_NUMBER, 4, 0, 13, NULL, "0 to 13"},
    {5, "cd_order", "RR95CDOrder", RR_FIELD_CHOICE, 4, 0, 2, cd_order_words, "normal, shuffle_disc, shuffle_all"},
    FLAG(5, "cd_repeat", "RR95CDRepeat"),
    {5, "cd_disc", "RR95CDDisc", RR_FIELD_CHOICE, 4, 0, 3, race_music_words, "pc_midi, 3do, band, ps1"},
    {5, "cd_track", "RR95CDTrack", RR_FIELD_NUMBER, 4, 0, 13, NULL, "0 to 13"},
    {5, "cd_position", "RR95CDPosition", RR_FIELD_NUMBER, 4, 0, 3600000, NULL, "milliseconds into that track"},
    {RR_SCHEMA_SOUND, "menu_music_volume", "RR95MenuMusicVolume", RR_FIELD_NUMBER, 4, 0, 100, NULL, "menu songs only, 0 to 100"},
    {RR_SCHEMA_SOUND, "pedestrian_volume", "RR95PedestrianVolume", RR_FIELD_NUMBER, 4, 0, 100, NULL, "pedestrian voices, 0 to 100"},
    {RR_SCHEMA_SOUND, "video_volume", "RR95VideoVolume", RR_FIELD_NUMBER, 4, 0, 100, NULL, "cutscenes, showroom videos and music videos, 0 to 100"},
    FLAG(RR_SCHEMA_SOUND, "menu_music_muted", "RR95MenuMusicMuted"),
    FLAG(RR_SCHEMA_SOUND, "pedestrian_muted", "RR95PedestrianMuted"),
    FLAG(RR_SCHEMA_SOUND, "video_muted", "RR95VideoMuted"),
    {RR_SCHEMA_LANGUAGE, "language", "RR95Language", RR_FIELD_CHOICE, 4, 0, 6, language_words,
     "auto, english, german, french, italian, spanish, finnish"},
    {RR_SCHEMA_LANGUAGE, "units", "RR95Units", RR_FIELD_CHOICE, 4, 0, 2, unit_words, "auto, metric, imperial"},
    FLAG(RR_SCHEMA_FEATURES, "anniversary_videos", "RR95AnniversaryVideos"),
    FLAG(RR_SCHEMA_FEATURES, "showroom_videos", "RR95ShowroomVideos"),
    FLAG(RR_SCHEMA_FEATURES, "menu_art", "RR95MenuArt"),
    FLAG(RR_SCHEMA_FEATURES, "sharp_text", "RR95SharpText"),
    FLAG(RR_SCHEMA_FEATURES, "full_color_sky", "RR95FullColorSky"),
    FLAG(RR_SCHEMA_FEATURES, "full_color_twin", "RR95FullColorTwin"),
    FLAG(RR_SCHEMA_FEATURES, "full_color_pictures", "RR95FullColorPictures"),
    FLAG(RR_SCHEMA_FEATURES, "every_restroom_picture", "RR95EveryRestroomPicture"),
    {RR_SCHEMA_FEATURES, "bike_colors", "RR95BikeColors", RR_FIELD_CHOICE, 4, 0, 2, bike_color_words,
     "original, fixed (like the 3DO), saturn"},
    FLAG(RR_SCHEMA_FEATURES, "rider_colors", "RR95RiderColors"),
    FLAG(RR_SCHEMA_FEATURES, "rider_colors_auto_spin", "RR95RiderColorsAutoSpin"),
    FLAG(RR_SCHEMA_FEATURES, "race_music", "RR95RaceMusic"),
    FLAG(RR_SCHEMA_FEATURES, "fast_midi_changes", "RR95FastMidiChanges"),
    FLAG(RR_SCHEMA_FEATURES, "skip_music_silence", "RR95SkipMusicSilence"),
    FLAG(RR_SCHEMA_FEATURES, "ps1_music", "RR95PS1Music"),
    {RR_SCHEMA_FEATURES, "cd_player", "RR95CDPlayer", RR_FIELD_CHOICE, 4, 0, 2, cd_player_words,
     "off, popup (when a song or disc changes), always"},
    FLAG(RR_SCHEMA_FEATURES, "cd_spin_noise", "RR95CDSpinNoise"),
    FLAG(RR_SCHEMA_FEATURES, "cd_remember_settings", "RR95CDRememberSettings"),
    FLAG(RR_SCHEMA_FEATURES, "cd_remember_song", "RR95CDRememberSong"),
    FLAG(RR_SCHEMA_FEATURES, "ps1_engines", "RR95PS1Engines"),
    {RR_SCHEMA_FEATURES, "rev_at_start", "RR95RevAtStart", RR_FIELD_CHOICE, 4, 0, 2, rev_words,
     "off, on (your bike revs on the grid), all (nearby riders rev too)"},
    {RR_SCHEMA_FEATURES, "siren", "RR95Siren", RR_FIELD_CHOICE, 4, 0, 1, siren_words, "pc, 3do"},
    FLAG(RR_SCHEMA_FEATURES, "hq_music", "RR95HQMusic"),
    FLAG(RR_SCHEMA_FEATURES, "hq_effects", "RR95HQEffects"),
    FLAG(RR_SCHEMA_FEATURES, "jessie_video_hq_audio", "RR95JessieVideoHQAudio"),
    FLAG(RR_SCHEMA_FEATURES, "skip_intro_and_credits", "RR95SkipIntroCredits"),
    FLAG(RR_SCHEMA_FEATURES, "game_in_background", "RR95GameInBackground"),
    FLAG(RR_SCHEMA_FEATURES, "opponent_options", "RR95OpponentOptions"),
    {RR_SCHEMA_FEATURES, "course_map", "RR95CourseMap", RR_FIELD_SWITCH, 1, 0, 2, course_map_words,
     "off, this_race, whole_course"},
    FLAG(RR_SCHEMA_FEATURES, "klub_grudge_fix", "RR95KlubGrudgeFix"),
    FLAG(RR_SCHEMA_FEATURES, "grudge_sheet", "RR95GrudgeSheet"),
    FLAG(RR_SCHEMA_FEATURES, "native_120hz", "RR95Native120Hz"),
    FLAG(RR_SCHEMA_FEATURES, "extended_resolutions", "RR95ExtendedResolutions"),
    FLAG(RR_SCHEMA_FEATURES, "full_race_detail", "RR95FullRaceDetail"),
    {RR_SCHEMA_FEATURES, "draw_distance", "RR95DrawDistance", RR_FIELD_CHOICE, 4, 0, 2, draw_distance_words,
     "normal (100%), high (150%), very_high (200%)"},
    FLAG(RR_SCHEMA_FEATURES, "lean_fix", "RR95LeanFix"),
    FLAG(RR_SCHEMA_FEATURES, "punch_shadow_fix", "RR95PunchShadowFix"),
    FLAG(RR_SCHEMA_FEATURES, "far_texture_colors", "RR95FarTextureColors"),
    FLAG(RR_SCHEMA_FEATURES, "tiled_building_ends", "RR95TiledBuildingEnds"),
    {RR_SCHEMA_FEATURES, "bike_menu_order_rat", "RR95BikeMenuOrderRat", RR_FIELD_CHOICE, 4, 0, 2, bike_menu_order_words,
     "original, left_to_right, right_to_left"},
    {RR_SCHEMA_FEATURES, "bike_menu_order_sport", "RR95BikeMenuOrderSport", RR_FIELD_CHOICE, 4, 0, 2, bike_menu_order_words,
     "original, left_to_right, right_to_left"},
    {RR_SCHEMA_FEATURES, "bike_menu_order_super", "RR95BikeMenuOrderSuper", RR_FIELD_CHOICE, 4, 0, 2, bike_menu_order_words,
     "original, left_to_right, right_to_left"},
    {RR_SCHEMA_FEATURES, "achievements", "RR95Achievements", RR_FIELD_CHOICE, 4, 0, 2, achievement_words,
     "on, quiet (no pop-ups), off (nothing is tracked)"},
    FLAG(RR_SCHEMA_FEATURES, "symmetric_steering", "RR95SymmetricSteering"),
    FLAG(RR_SCHEMA_FEATURES, "fork_cop_fix", "RR95ForkCopFix"),
    FLAG(RR_SCHEMA_FEATURES, "city_pedestrian_fix", "RR95CityPedestrianFix"),
    FLAG(RR_SCHEMA_FEATURES, "menu_navigation", "RR95MenuNavigation"),
    FLAG(RR_SCHEMA_FEATURES, "ps1_controls", "RR95PS1Controls"),
    FLAG(RR_SCHEMA_FEATURES, "vibration", "RR95Vibration"),
    FLAG(RR_SCHEMA_FEATURES, "taunt_angers_riders", "RR95TauntAngersRiders"),
    {RR_SCHEMA_FEATURES, "odometer", "RR95Odometer", RR_FIELD_CHOICE, 4, 0, 1, odometer_words, "ridden, remaining"},
    {RR_SCHEMA_SAVED, "controls", "Controls", RR_FIELD_HEX, 0, 0, 0, NULL, NULL},
    {RR_SCHEMA_SAVED, "classic_controls", "RR95ClassicControls", RR_FIELD_HEX, 11, 0, 0, NULL, NULL},
    {RR_SCHEMA_SAVED, "music_controls", "RR95MusicControls", RR_FIELD_HEX, 3, 0, 0, NULL, NULL},
    {RR_SCHEMA_SAVED, "taunt_controls", "RR95TauntControls", RR_FIELD_HEX, 4, 0, 0, NULL, NULL},
    {RR_SCHEMA_SAVED, "mixer", "Mixer", RR_FIELD_HEX, 0, 0, 0, NULL, NULL},
    TEXT(RR_SCHEMA_SAVED, "last_dialed", "Redial", 16, NULL),
    TEXT(RR_SCHEMA_SAVED, "last_ipx_host", "Reconnect", 16, NULL),
};
const size_t rr_schema_field_count = sizeof rr_schema_fields / sizeof rr_schema_fields[0];

static const char *const retired_notes[][2] = {
    {"; Set from --data-dir every time the game starts.",
     "; Where your Road Rash files are. rr95 finds them and keeps the folder here."},
};

const char *rr_schema_updated_note(const char *line)
{
    for (size_t i = 0; i < sizeof retired_notes / sizeof retired_notes[0]; ++i) {
        if (!strcmp(line, retired_notes[i][0])) {
            return retired_notes[i][1];
        }
    }
    return line;
}
