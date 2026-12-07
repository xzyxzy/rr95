#ifndef RR95_DISPLAY_LOOK_MENU_STUBS_H
#define RR95_DISPLAY_LOOK_MENU_STUBS_H

#include "../src/features/clouds.h"
#include "../src/features/sky_gradient.h"
#include "../src/features/race_picture.h"
#include "../src/features/race_resolution.h"
#include "../src/features/race_detail.h"
#include "../src/features/draw_distance.h"
#include "../src/features/full_color_twin.h"
#include "../src/features/full_color_sky.h"
#include "../src/features/bike_shadows.h"
#include "../src/features/distance_haze.h"
#include "../src/features/course_map.h"

static RRSkyStyle sky_style;
static bool sky_saturn_ready = true, fail_look;
static RRClouds clouds_setting = RR_CLOUDS_MOVING;
static unsigned clouds_missing;
static int clouds_scans;
static RRRacePicture race_picture;
static RRRaceResolution high_resolution;
static bool extended_resolutions = true;
bool rr95_race_resolution_enabled(void) { return extended_resolutions; }
RRRaceResolution rr95_race_resolution_choice(void) { return extended_resolutions ? high_resolution : RR_RACE_480P; }
bool rr95_race_resolution_select(RRRaceResolution value)
{
    if (fail_look) { fail_look = false; return false; }
    high_resolution = value;
    return true;
}
static RRBikeShadows bike_shadows = RR_BIKE_SHADOWS_3DO;

RRBikeShadows rr95_bike_shadows_choice(void) { return bike_shadows; }
bool rr95_bike_shadows_select(RRBikeShadows choice)
{
    if (fail_look) { fail_look = false; return false; }
    if (choice < 0 || choice >= RR_BIKE_SHADOWS_COUNT) return false;
    bike_shadows = choice;
    return true;
}

static RRDistanceHaze haze_setting;

RRDistanceHaze rr95_distance_haze_choice(void) { return haze_setting; }
bool rr95_distance_haze_select(RRDistanceHaze choice)
{
    if (fail_look) { fail_look = false; return false; }
    if (choice < 0 || choice >= RR_DISTANCE_HAZE_COUNT) return false;
    haze_setting = choice;
    return true;
}

static bool full_race_detail = true;

static RRDrawDistance draw_distance;
RRDrawDistance rr95_draw_distance_choice(void) { return draw_distance; }
bool rr95_draw_distance_select(RRDrawDistance value)
{
    if (fail_look) { fail_look = false; return false; }
    draw_distance = value;
    return true;
}

bool rr95_race_detail_enabled(void) { return full_race_detail; }
bool rr95_race_detail_select(bool value)
{
    if (fail_look) { fail_look = false; return false; }
    full_race_detail = value;
    return true;
}

static RRSkyFilter sky_filter;

RRSkyFilter rr95_sky_filter_choice(void) { return sky_filter; }
bool rr95_sky_filter_select(RRSkyFilter choice)
{
    if (fail_look) { fail_look = false; return false; }
    if (choice < 0 || choice >= RR_SKY_FILTER_COUNT) return false;
    sky_filter = choice;
    return true;
}

static bool race_twin;

bool rr95_twin_enabled(void) { return race_twin; }
bool rr95_twin_select(bool value)
{
    if (fail_look) { fail_look = false; return false; }
    race_twin = value;
    return true;
}

static RRCourseMapMode course_map;
static bool fail_course_map;

bool rr95_course_map_enabled(void) { return course_map != RR95_MAP_OFF; }
RRCourseMapMode rr95_course_map_mode(void) { return course_map; }
bool rr95_course_map_select(RRCourseMapMode value)
{
    if (fail_course_map) { fail_course_map = false; return false; }
    course_map = value;
    return true;
}

RRRacePicture rr95_race_picture_choice(void) { return race_picture; }
bool rr95_race_picture_select(RRRacePicture choice)
{
    if (fail_look) { fail_look = false; return false; }
    if (choice < 0 || choice >= RR_RACE_PICTURE_COUNT) return false;
    race_picture = choice;
    return true;
}

RRSkyStyle rr95_sky_style_choice(void) { return sky_style; }
bool rr95_sky_style_available(RRSkyStyle style)
{
    return style == RR_SKY_FLAT || (style == RR_SKY_SATURN && sky_saturn_ready);
}
bool rr95_sky_style_select(RRSkyStyle style)
{
    if (fail_look) { fail_look = false; return false; }
    if (!rr95_sky_style_available(style)) return false;
    sky_style = style;
    return true;
}
bool rr95_clouds_available(RRClouds choice)
{
    ++clouds_scans;
    return choice >= 0 && choice < RR_CLOUDS_COUNT && !(clouds_missing & 1u << choice);
}
RRClouds rr95_clouds_setting(void) { return clouds_setting; }
RRClouds rr95_clouds_mode(void)
{
    if (!(clouds_missing & 1u << clouds_setting)) return clouds_setting;
    return clouds_missing & 1u << RR_CLOUDS_MOVING ? RR_CLOUDS_ORIGINAL : RR_CLOUDS_MOVING;
}
bool rr95_clouds_select(RRClouds choice)
{
    if (fail_look) { fail_look = false; return false; }
    if (!rr95_clouds_available(choice)) return false;
    clouds_setting = choice;
    return true;
}

#endif
