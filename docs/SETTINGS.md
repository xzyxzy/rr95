# rr95.ini settings

On Linux and Steam Deck, look for `rr95.ini` beside `rr95` or in `$XDG_DATA_HOME/rr95` (usually `~/.local/share/rr95`).

On Windows, rr95 prefers a writable `rr95.ini` beside `rr95.exe`. If it cannot save or create that file, it
uses `rr95\rr95.ini` under your Windows Documents folder (including a redirected Documents
folder). An existing writable Documents INI is preferred over a missing or unwritable portable
INI. If there is no Documents INI yet, rr95 carries over the settings it can read from the
portable file without changing it.

If the executable is inside your original Road Rash game folder, rr95 uses the Documents location
without trying to write beside the EXE. An explicit `--settings <file>` is not redirected. If no
allowed settings path can be saved, rr95 shows the failing path and error. New saves and
achievements are stored beside the active INI; existing saves are not moved.

Close the game before editing the file. You can also change most settings in the menus;
the last column shows where. Open **Options** from the **Restroom**.

## [Game files]

| Setting | Values | Default | What it does |
|---|---|---|---|
| `data_folder` | A folder | Found on first start | The Road Rash game folder in use. rr95 finds it on its own and saves it here on every start. |

## [Display]

| Setting | Values | Default | What it does |
|---|---|---|---|
| `high_res_races` | `true`, `false` | `true` | Use the selected high-resolution mode or the original 320x240 race. Options > Display > Race Resolution. |
| `race_height` | `480p`, `540p`, `720p`, `1080p` | `480p` | High-resolution race picture. The extended modes are 720x540, 960x720, and 1440x1080 at 4:3, or 960x540, 1280x720, and 1920x1080 at 16:9 with Widescreen on. Extended modes do not use an inset. |
| `window_mode` | `windowed`, `borderless` | `borderless` | A window, or borderless fullscreen. Options > Display > Window. |
| `window_width`, `window_height` | `320` to `16384`, `240` to `16384` | `1280` and `960`, or the largest whole multiple of 640x480 that fits the screen | The window's inside size, without its frame. Options > Display > Window, or resize the window. |
| `window_x`, `window_y` | `-32768` to `32767` | Not set | Where the window was left on the desktop. Saved by the game. |
| `window_maximized` | `true`, `false` | `false` | Whether the window was left maximized. Saved by the game. |
| `fullscreen_monitor` | `0` to `255` | `0` | The monitor for fullscreen. `0` follows the primary monitor; other numbers match `--list-monitors`. Options > Display > Monitor. |
| `frame_limit` | `30`, `60`, `120` | `120` | Frame rate in local races. `30` and `60` keep the original 60 Hz simulation; `120` runs it at 120 Hz. Options > Display > FPS Limit. |
| `vsync` | `true`, `false` | `true` | Wait for the monitor before showing each frame, so pictures never tear. |
| `integer_scaling` | `true`, `false` | `false` | Scale by whole pixels instead of filling the window. Options > Display > Scaling. |
| `race_picture` | `crisp`, `smooth` | `crisp` | `smooth` blends pixels when the race picture is enlarged. Options > Display > Race Picture > Filter. |
| `widescreen` | `true`, `false` | `true` | Races take the window's shape and menus fill the window. Off keeps 4:3. Options > Display > Widescreen. |
| `clouds` | `original`, `moving`, `3do` | `moving` | The painted PC sky, drifting clouds made from the PC's unused cloud pictures, or the 3DO's own clouds. Options > Display > Sky And Clouds. |
| `sky` | `flat`, `saturn` | `flat` | The PC sky, or a smooth gradient like the Saturn version's. Options > Display > Sky And Clouds. |
| `sky_filter` | `smooth`, `crisp` | `smooth` | How the full-color sky and clouds are enlarged: `smooth` blends their pixels, `crisp` keeps them sharp. Options > Display > Race Picture > Sky Filter. |
| `bike_shadows` | `solid`, `3do` | `3do` | Draw solid shadows or let the road show through them. Options > Gameplay > Bike Shadows. |
| `distance_haze` | `off`, `3do` | `off` | Fade distant scenery toward gray like the 3DO version. With Race Colors on 32-bit color the fade grows smoothly with distance, reaching each of the 3DO's levels where the 3DO's own step ends, instead of in steps. Options > Display > Sky And Clouds. |
| `inset_view` | `true`, `false` | `false` | Show the low-resolution race inside a picture frame. Options > Display > Race Resolution. |
| `inset_shape` | `classic`, `wide` | `classic` | Choose the frame shape for inset races. Options > Display > Race Resolution. |
| `high_res_bikers` | `true`, `false` | `true` | High-resolution rider pictures. Options > Display > Biker Resolution. |
| `high_res_cars` | `true`, `false` | `true` | The original game's high-resolution car setting. |
| `alternate_artwork` | `true`, `false` | `false` | The original game's alternate artwork setting. |
| `videos` | `off`, `small`, `full` | `full` | The original video setting. The video quality choices write `off` or `full`. |
| `video_quality` | `standard`, `hi_res`, `hi_res_upscaled` | `hi_res_upscaled` | Cutscene version: the original videos, or the 30th Anniversary Edition's hi-res or upscaled ones. A missing version falls back to another. Options > Videos > Cutscenes. |
| `showroom_quality` | `original`, `restored`, `upscaled` | `upscaled` | Bike showroom video version. Options > Videos > Showroom Videos. |
| `menu_fonts` | `shareable`, `windows` | `windows` | Linux and Steam Deck use [Windows fonts](#menu-fonts) by default. If `windows-fonts.bin` is missing or unreadable, rr95 automatically uses `shareable` (the game's fonts and bundled Liberation fonts). |

<a id="menu-fonts"></a>
<details>
<summary>Use Windows fonts on Linux or Steam Deck</summary>

To skip the bundled `rr95data/FONTS/windows-fonts.bin`, set `menu_fonts = shareable` under `[Display]` in `rr95.ini` and restart rr95. Futura Condensed and Badloc still come from the game's own DLLs.

To make a personal replacement, [build rr95 on Windows](BUILDING.md) and run this in PowerShell from the source folder.

```powershell
.\build\release\bin\rr95-fontbake.exe --standard --out windows-fonts.bin
```

Back up the bundled file before replacing it. For missing sizes, rr95 uses the shareable fonts and writes `rr95data/FONTS/windows-fonts-missing.txt`. To add them, copy the list and your current file to Windows, rename the binary to `old.bin` and add `--merge old.bin --keys windows-fonts-missing.txt` to the command above.

Windows builds use this setting only when testing the [Linux menu renderer](BUILDING.md#test-menu-renderer).

</details>

## [Race]

| Setting | Values | Default | What it does |
|---|---|---|---|
| `dashboard` | `full`, `mini`, `off` | `full` | The game's race dashboard setting. |
| `opponent_list` | `true`, `false` | `false` | The game's opponent list setting. |
| `chat` | `off`, `small`, `large` | `off` | The chat box in network races. |
| `opponents` | `0` to `250` | `14` | Computer riders in Thrash and Big Game. `14` is the original field. Options > Gameplay > Opponents. |
| `start_position` | `0` to `251` | `0` | Your place on the starting grid, from first to last. `0` keeps the original grid. Options > Gameplay > Grid Position. |
| `cop_frequency` | `off`, `normal`, `more`, `lots` | `normal` | How often cops appear in single-player races. Options > Gameplay > Cops > Cop Frequency. |
| `cop_aggression` | `calm`, `normal`, `mean` | `normal` | How hard cops chase and fight you in single-player races. Options > Gameplay > Cops > Cop Aggression. |
| `rider_aggression` | `none`, `calm`, `normal`, `mean` | `normal` | How readily computer riders fight in single-player races. Options > Gameplay > Rider Aggression. |

## [Multiplayer]

| Setting | Values | Default | What it does |
|---|---|---|---|
| `check_dialup` | `true`, `false` | `false` | The original game's dial-up check. |
| `lan_address` | `auto`, or an IPv4 address of this PC | `auto` | The network adapter used for LAN races. `auto` picks one for you. |
| `chat_f1` to `chat_f8` | Text, up to 59 characters | Not set | Quick chat lines for network races, set in the game. |

## [Player]

| Setting | Values | Default | What it does |
|---|---|---|---|
| `name` | Text, up to 19 characters | Not set | Your player name, set in the game. Restroom > Player Name. |
| `rider_livery` | Outfit colors | Original colors | Your rider and bike colors in Thrash Mode and new careers. Options > Gameplay > Custom Rider. |
| `livery_1` to `livery_8` | Outfit name and colors | Not set | The eight outfit slots in Custom Rider > Outfits. |

## [Music]

| Setting | Values | Default | What it does |
|---|---|---|---|
| `race_music` | `pc_midi`, `3do`, `ps1`, `band` | `pc_midi` | The race soundtrack: PC MIDI, the 3DO or PS1 music, or a random band song each race. Menu music is not affected. Options > Audio > Race Music. |
| `group`, `track` | `0` to `5`, `0` to `13` | `0` | The jukebox song played last. Saved by the game. |
| `cd_order`, `cd_repeat` | `normal`, `shuffle_disc`, `shuffle_all`; `true`, `false` | `normal`, `false` | The CD player's play order and repeat, kept while `cd_remember_settings` is on. |
| `cd_disc`, `cd_track`, `cd_position` | `pc_midi`, `3do`, `band`, `ps1`; `0` to `13`; `0` to `3600000` | none | Where the last race's song stopped, in milliseconds. Written at the end of each race while `cd_remember_song` is on. |

On Linux and Steam Deck, MIDI music uses the bundled `GM.sf2`. To use another bank, put a General MIDI `.sf2` in `rr95data/SOUNDFONTS/` or set `RR95_SOUNDFONT` to its full path.

## [Sound]

| Setting | Values | Default | What it does |
|---|---|---|---|
| `menu_music_volume` | `0` to `100` | `80` | Menu song volume, scaled by Master Volume. Restroom > Sound Mix > Menu Music. A level saved under the old Interface Volume row is folded in once. |
| `pedestrian_volume` | `0` to `100` | `80` | Pedestrian voice volume. Restroom > Sound Mix > Pedestrians. |
| `video_volume` | `0` to `100` | `80` | Volume of cutscenes, showroom videos and music videos, scaled by Master Volume. Restroom > Sound Mix > Videos. |
| `menu_music_muted` | `true`, `false` | `false` | Mutes menu songs and keeps their level. Restroom > Sound Mix. |
| `pedestrian_muted` | `true`, `false` | `false` | Mutes pedestrian voices and keeps their level. Restroom > Sound Mix. |
| `video_muted` | `true`, `false` | `false` | Mutes cutscenes, showroom videos and music videos, and keeps their level. Restroom > Sound Mix. |

## [Language]

| Setting | Values | Default | What it does |
|---|---|---|---|
| `language` | `auto`, `english`, `german`, `french`, `italian`, `spanish` | `auto` | The game's language. `auto` follows Windows, with English when Windows uses another language. Options > Language & Units. |
| `units` | `auto`, `metric`, `imperial` | `auto` | Speed and distance units. Options > Language & Units. |

## [Features]

These settings control the features rr95 adds to the original game.

| Setting | Values | Default | What it does |
|---|---|---|---|
| `anniversary_videos` | `true`, `false` | `true` | Plays the 30th Anniversary Edition's videos and offers the Cutscenes quality choice. |
| `showroom_videos` | `true`, `false` | `true` | Gives bike showroom videos their own quality choice and the high-quality clips. |
| `menu_art` | `true`, `false` | `true` | Upscaled menu art and bike shop pictures. Options > Display > Menu Art. |
| `sharp_text` | `true`, `false` | `true` | Menu text, button pictures and the course map drawn at the window's resolution; off keeps the map in the race picture's own pixels. Options > Display > High-Res Font. |
| `full_color_sky` | `true`, `false` | `true` | Draws the race sky and clouds in full color, smooth at any window size. |
| `full_color_twin` | `true`, `false` | `true` | Shows races from a 32-bit copy of the race picture. 3DO bike shadows blend with the road, Distance Haze fades smoothly, and Custom Rider colors show as chosen. Options > Display > Race Picture > Race Colors (8-bit color or 32-bit color), from the next race. |
| `full_color_pictures` | `true`, `false` | `true` | Shows the original menu pictures in full color, without banding and grain. |
| `every_restroom_picture` | `true`, `false` | `true` | Use all available Restroom pictures on the track picker instead of the original two. |
| `bike_colors` | `original`, `fixed`, `saturn` | `original` | Bike paint as shipped, fixed to match the 3DO, or the Saturn version's colors. Options > Gameplay > Bike Colors. |
| `rider_colors` | `true`, `false` | `true` | Enable custom rider and bike colors. Options > Gameplay > Custom Rider. |
| `rider_colors_auto_spin` | `true`, `false` | `true` | Rotate the bike in the Custom Rider preview. |
| `race_music` | `true`, `false` | `true` | The rr95 race soundtracks and the Race Music row. |
| `fast_midi_changes` | `true`, `false` | `true` | Keeps PC MIDI ready for faster track and disc changes. |
| `skip_music_silence` | `true`, `false` | `true` | Skips silence at the start and end of high-quality band songs. |
| `ps1_music` | `true`, `false` | `true` | The PS1 Music choice in Race Music. |
| `cd_player` | `off`, `popup`, `always` | `popup` | Show the CD player on track or disc changes, keep it visible, or hide it. Highlight Options > Audio > CD Player for the shortcuts. |
| `cd_spin_noise` | `true`, `false` | `false` | Play the drive sound on disc changes. Options > Audio > CD Player > CD Spin Noise. |
| `cd_remember_settings` | `true`, `false` | `true` | Keep the CD player's shuffle and repeat between races and launches. Options > Audio > CD Player > Remember Settings. |
| `cd_remember_song` | `true`, `false` | `false` | Start the next race on the same disc and track, where the last race left off. If that song is gone, the race starts as usual. Options > Audio > CD Player > Remember Song. |
| `ps1_engines` | `true`, `false` | `false` | PS1 engine sounds. Options > Audio > Engine Sound. |
| `rev_at_start` | `off`, `on`, `all` | `all` | Rev your bike on the starting grid. With `all`, nearby riders rev too. Options > Audio > Rev at Start. |
| `siren` | `pc`, `3do` | `pc` | Choose the PC or 3DO police siren. Options > Audio > Siren. |
| `hq_music` | `true`, `false` | `true` when HQ songs are installed | High-quality band music in menus, the jukebox and Band Songs races. Options > Audio > HQ Music. |
| `hq_effects` | `true`, `false` | `true` when a matching sound pack is installed | High-quality sound effects. Options > Audio > HQ Effects. |
| `jessie_video_hq_audio` | `true`, `false` | `true` | Plays the 30th Anniversary Edition's Jessie video with the HQ song. |
| `skip_intro_and_credits` | `true`, `false` | `false` | Starts at the menus without the intro and credits. Options > Videos > Skip Intro And Credits. |
| `game_in_background` | `true`, `false` | `false` | Keeps the game running while its window is not focused: single-player races go on, the controller works in menus and races, and sound keeps playing. Off opens the pause screen in a single-player race, mutes the sound and ignores the controller until the window is focused again. Options > Gameplay > Game In Background. |
| `opponent_options` | `true`, `false` | `true` | The Opponents and Grid Position rows. Off races the original field. |
| `course_map` | `off`, `this_race`, `whole_course` | `off` | Show a course map during races: only this race's route, or the whole course with this race's route lit. The older `true` and `false` still read as `whole_course` and `off`. Options > Gameplay > Course Map. |
| `klub_grudge_fix` | `true`, `false` | `true` | Klub riders answer based on how you treated them, fixing a 1996 bug. |
| `grudge_sheet` | `true`, `false` | `true` | The Bad Blood note in the Klub's Schmooze screen. |
| `native_120hz` | `true`, `false` | `true` | The native 120 Hz mode used by FPS Limit 120 in local races. |
| `extended_resolutions` | `true`, `false` | `true` | Offer 540p, 720p, and 1080p in Race Resolution. Off keeps the original resolutions. |
| `full_race_detail` | `true`, `false` | `true` | Keep distant riders and traffic moving smoothly and using their close-up artwork. Options > Display > Race Picture > Full Race Detail. |
| `draw_distance` | `normal`, `high`, `very_high` | `normal` | How far ahead you can see in a race. Normal is the original distance (100%), High is 150%, and Very High is 200%. Options > Display > Race Picture > Draw Distance. |
| `lean_fix` | `true`, `false` | `true` | Leaning moves one step per frame like the 3DO, fixing a 1996 double step. |
| `punch_shadow_fix` | `true`, `false` | `true` | Keep the rider's shadow from disappearing during a forward punch. |
| `far_texture_colors` | `true`, `false` | `true` | Removes the stray pink and other wrong colors from distant buildings and roadside objects, fixing a 1996 data flaw. |
| `tiled_building_ends` | `true`, `false` | `true` | Repeats the brick and windows across the end walls of tall City buildings instead of stretching one copy, so the windows match the front. |
| `bike_menu_order_rat`, `bike_menu_order_sport`, `bike_menu_order_super` | `original`, `left_to_right`, `right_to_left` | `original` | Choose the order of bikes in each shop. |
| `achievements` | `on`, `quiet`, `off` | `on` | Track achievements with pop-ups, track them silently, or turn tracking off. Options > Achievements. |
| `symmetric_steering` | `true`, `false` | `true` | Stick steering feels the same to the left and the right. |
| `fork_cop_fix` | `true`, `false` | `true` | Keep cops on the road at right-hand forks in The City. |
| `city_pedestrian_fix` | `true`, `false` | `true` | Show pedestrians whose original animation was invisible in The City. Collisions and voices are unchanged. |
| `menu_navigation` | `true`, `false` | `false` | Left and Right walk every menu button and wrap around, with a steady repeat. |
| `ps1_controls` | `true`, `false` | `false` | Classic controls, a PlayStation-style layout. Restroom > Configure Input > Classic controls. |
| `vibration` | `true`, `false` | `false` | Vibrates only while you play with the controller, even if you switch mid-race. Restroom > Configure Input > Vibration. |
| `taunt_angers_riders` | `true`, `false` | `true` | Taunting increases a nearby computer rider's grudge against you. |
| `odometer` | `ridden`, `remaining` | `ridden` | What the race dashboard counts: the distance ridden, or the distance remaining to the finish. Options > Gameplay > Odometer. |

## [Saved by the game, do not edit]

| Setting | Values | Default | What it does |
|---|---|---|---|
| `controls` | Hex bytes | The game's defaults | Keyboard and controller bindings. Restroom > Configure Input. |
| `classic_controls` | Eleven hex bytes | `01 03 28 05 04 08 07 02 00 26 06` | Classic controller bindings, kept apart from the standard ones. |
| `music_controls` | Three hex bytes | `86 0a 0a` | The first byte is the CD key (Del); the next two are the standard and Classic controller buttons (Start). Set them in Options > Audio > CD Player > CD Button. Rebinding Dismount leaves the CD key alone. Configure Input > Keyboard Defaults restores Del. |
| `taunt_controls` | Four hex bytes | `74 09 09 01` | Taunt bindings. The defaults are T on the keyboard and Select/Back on either controller layout. Restroom > Configure Input. |
| `mixer` | Hex bytes | The game's defaults | Sound Mix levels of the original channels. The old Interface Volume channel is kept at 100 and unmuted. |
| `last_dialed`, `last_ipx_host` | Text, up to 15 characters | Not set | The last number dialed and the last IPX host, from the original network screens. |

## Editing tips

- Switches also accept `yes`/`no`, `on`/`off` or `1`/`0`. Capitalization does not matter.
- Start a comment with `;` or `#`. For a comment after a value, put a space before the marker.
- If an edit does not take effect, check the log for `settings: line` and the line number.
