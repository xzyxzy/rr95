#include "achievements.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void shim_log(const char *format, ...);

const RRAchievementDef rr_achievement_defs[RR_ACH_COUNT] = {
    {"city_master", "City Master", "Levels 1 to 5 on The City in one Thrash sitting",
     "Clear levels 1 to 5 in a row in one Thrash sitting.", 1, 0},
    {"peninsula_master", "Peninsula Master", "Levels 1 to 5 on The Peninsula in one Thrash sitting",
     "Clear levels 1 to 5 in a row in one Thrash sitting.", 3, 0},
    {"napa_master", "Napa Master", "Levels 1 to 5 on Napa Valley in one Thrash sitting",
     "Clear levels 1 to 5 in a row in one Thrash sitting.", 4, 0},
    {"crowd_control", "Crowd Control", "Win a race against 250 opponents",
     "Finish first in a race against 250 opponents.", 0, 0},
    {"sierra_master", "Sierra Master", "Levels 1 to 5 on Sierra Nevada in one Thrash sitting",
     "Clear levels 1 to 5 in a row in one Thrash sitting.", 2, 0},
    {"pacific_coast_master", "Pacific Coast Master", "Levels 1 to 5 on the Pacific Coast in one Thrash sitting",
     "Clear levels 1 to 5 in a row in one Thrash sitting.", 5, 0},
    {"thrash_champion", "Thrash Champion", "Master all five courses",
     "Earn all five course masters.", 0, RR_ACH_COURSES},
    {"most_wanted", "Most Wanted", "Win at level 5 with Lots of cops and everyone Mean",
     "Win at level 5 with Lots of cops, Mean cops and Mean riders.", 0,
     0},
    {"big_game_champion", "Big Game Champion", "Beat Big Game Mode",
     "Win all five courses at level 5 in Big Game Mode.", 0, 0},
    {"every_face_on_the_podium", "Every Face On The Podium", "Beat Big Game with every character",
     "Beat Big Game Mode with all eight characters.", 0, RR_ACH_CHARACTERS},
    {"road_rash_legend", "Road Rash Legend", "Unlock every other achievement",
     "Unlock every other achievement.", 0, RR_ACH_COUNT - 1},
};

typedef struct Extra {
    char section[64];
    char line[RR_ACH_LINE_LIMIT];
} Extra;

static struct {
    char path[1024];
    bool unlocked[RR_ACH_COUNT];
    char date[RR_ACH_COUNT][24];
    uint32_t champions;
    Extra extras[RR_ACH_EXTRA_LINES];
    size_t extra_count;
    bool bad, blocked;
    RRAchievementSwitch value;
    bool test_flag, test_switches;
    bool race_open;
    RRRaceFacts race;
    int streak[RR_ACH_COURSES + 1];
    int queue[RR_ACH_QUEUE];
    int head, count;
    bool showing;
    uint64_t shown_at, gap_until, serial;
} state;

static RRSettings *store;

void rr_ach_reset(void)
{
    memset(&state, 0, sizeof state);
}

const char *rr_ach_path(void) { return state.path; }
bool rr_ach_file_was_bad(void) { return state.bad; }
RRAchievementSwitch rr_ach_switch(void) { return state.value; }
size_t rr_ach_extra_count(void) { return state.extra_count; }
uint32_t rr_ach_champions(void) { return state.champions; }

void rr_ach_set_test(bool test_flag, bool test_switches)
{
    state.test_flag = test_flag;
    state.test_switches = test_switches;
}

int rr_ach_find(const char *id)
{
    for (int i = 0; id && i < RR_ACH_COUNT; ++i)
        if (!strcmp(rr_achievement_defs[i].id, id)) return i;
    return -1;
}

bool rr_ach_unlocked(int id) { return id >= 0 && id < RR_ACH_COUNT && state.unlocked[id]; }
const char *rr_ach_date(int id) { return rr_ach_unlocked(id) ? state.date[id] : ""; }

int rr_ach_unlocked_count(void)
{
    int count = 0;
    for (int i = 0; i < RR_ACH_COUNT; ++i) count += state.unlocked[i];
    return count;
}

static int masters(void)
{
    int count = 0;
    for (int i = 0; i < RR_ACH_COUNT; ++i) count += rr_achievement_defs[i].course && state.unlocked[i];
    return count;
}

static int champion_count(void)
{
    int count = 0;
    for (int i = 1; i <= RR_ACH_CHARACTERS; ++i) count += (state.champions >> i) & 1;
    return count;
}

int rr_ach_streak(int course)
{
    return course >= 1 && course <= RR_ACH_COURSES ? state.streak[course] : 0;
}

int rr_ach_progress(int id, int *target)
{
    int goal = 0, value = 0;
    if (id == RR_ACH_THRASH_CHAMPION) goal = RR_ACH_COURSES, value = masters();
    else if (id == RR_ACH_EVERY_FACE) goal = RR_ACH_CHARACTERS, value = champion_count();
    else if (id == RR_ACH_LEGEND) goal = RR_ACH_COUNT - 1, value = rr_ach_unlocked_count() - state.unlocked[RR_ACH_LEGEND];
    else if (id >= 0 && id < RR_ACH_COUNT && rr_achievement_defs[id].course)
        goal = RR_ACH_LEVELS, value = state.streak[rr_achievement_defs[id].course];
    if (target) *target = goal;
    return value;
}

static char *trim(char *text)
{
    while (*text == ' ' || *text == '\t') ++text;
    size_t length = strlen(text);
    while (length && (text[length - 1] == ' ' || text[length - 1] == '\t' || text[length - 1] == '\r'))
        text[--length] = 0;
    return text;
}

static bool same(const char *a, const char *b)
{
    for (; *a && *b; ++a, ++b)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    return !*a && !*b;
}

static bool digits(const char *text, int count)
{
    for (int i = 0; i < count; ++i)
        if (!isdigit((unsigned char)text[i])) return false;
    return true;
}

static bool valid_date(const char *text)
{
    size_t length = strlen(text);
    if (length != 10 && length != 16) return false;
    if (!digits(text, 4) || text[4] != '-' || !digits(text + 5, 2) || text[7] != '-' || !digits(text + 8, 2))
        return false;
    int month = atoi(text + 5), day = atoi(text + 8);
    if (month < 1 || month > 12 || day < 1 || day > 31) return false;
    if (length == 10) return true;
    if (text[10] != ' ' || !digits(text + 11, 2) || text[13] != ':' || !digits(text + 14, 2)) return false;
    return atoi(text + 11) < 24 && atoi(text + 14) < 60;
}

static bool locked_word(const char *value)
{
    static const char *const words[] = {"", "no", "false", "0", "off", "locked"};
    for (size_t i = 0; i < sizeof words / sizeof words[0]; ++i)
        if (same(value, words[i])) return true;
    return false;
}

static void keep_extra(const char *section, const char *line)
{
    if (state.extra_count >= RR_ACH_EXTRA_LINES) return;
    Extra *extra = &state.extras[state.extra_count++];
    snprintf(extra->section, sizeof extra->section, "%s", section);
    snprintf(extra->line, sizeof extra->line, "%s", line);
}

static void read_champions(const char *value)
{
    const char *at = value;
    while (*at) {
        while (*at && !isdigit((unsigned char)*at)) ++at;
        if (!*at) break;
        long number = strtol(at, (char **)&at, 10);
        if (number >= 1 && number <= RR_ACH_CHARACTERS) state.champions |= 1u << number;
    }
}

static bool plain_text(const unsigned char *data, size_t size)
{
    for (size_t i = 0; i < size; ++i) {
        unsigned char c = data[i];
        if (c < 0x20 && c != '\n' && c != '\r' && c != '\t') return false;
        if (c == 0x7f) return false;
    }
    return true;
}

static bool parse(char *text, size_t size)
{
    if (!plain_text((const unsigned char *)text, size)) return false;
    if (size >= 3 && (unsigned char)text[0] == 0xef && (unsigned char)text[1] == 0xbb && (unsigned char)text[2] == 0xbf)
        text += 3;
    enum { NONE, ACHIEVEMENTS, BIG_GAME, OTHER } section = NONE;
    char other[64] = "";
    bool known = false, content = false;
    for (char *line = text; line && *line;) {
        char *next = strchr(line, '\n');
        if (next) *next++ = 0;
        if (strlen(line) >= RR_ACH_LINE_LIMIT) return false;
        char raw[RR_ACH_LINE_LIMIT];
        snprintf(raw, sizeof raw, "%s", line);
        char *body = trim(line);
        if (*body) content = true;
        if (!*body) {
            line = next;
            continue;
        }
        if (*body == '[') {
            char *close = strchr(body, ']');
            if (!close) {
                line = next;
                continue;
            }
            *close = 0;
            char *name = trim(body + 1);
            if (same(name, "Achievements")) section = ACHIEVEMENTS, known = true;
            else if (same(name, "Big Game")) section = BIG_GAME, known = true;
            else {
                section = OTHER;
                snprintf(other, sizeof other, "%s", name);
                keep_extra(other, trim(raw));
            }
            line = next;
            continue;
        }
        if (section == OTHER) {
            keep_extra(other, trim(raw));
            line = next;
            continue;
        }
        if (*body == ';' || *body == '#' || section == NONE) {
            line = next;
            continue;
        }
        char *equals = strchr(body, '=');
        if (!equals) {
            line = next;
            continue;
        }
        *equals = 0;
        char *key = trim(body), *value = equals + 1;
        char *comment = strchr(value, ';');
        if (comment) *comment = 0;
        value = trim(value);
        if (section == ACHIEVEMENTS) {
            int id = -1;
            for (int i = 0; i < RR_ACH_COUNT; ++i)
                if (same(key, rr_achievement_defs[i].id)) id = i;
            if (id >= 0) {
                state.unlocked[id] = !locked_word(value);
                snprintf(state.date[id], sizeof state.date[id], "%s", state.unlocked[id] && valid_date(value) ? value : "");
            } else if (!same(key, "version")) {
                keep_extra("Achievements", trim(raw));
            }
        } else if (same(key, "champions")) {
            read_champions(value);
        } else {
            keep_extra("Big Game", trim(raw));
        }
        line = next;
    }
    return known || !content;
}

bool rr_ach_open(const char *path)
{
    RRAchievementSwitch value = state.value;
    bool test_flag = state.test_flag, test_switches = state.test_switches;
    rr_ach_reset();
    state.value = value;
    state.test_flag = test_flag;
    state.test_switches = test_switches;
    if (!path || snprintf(state.path, sizeof state.path, "%s", path) >= (int)sizeof state.path) {
        state.path[0] = 0;
        return false;
    }
    errno = 0;
    FILE *file = fopen(path, "rb");
    if (!file) {
        if (errno == ENOENT) return true;
        state.bad = state.blocked = true;
        shim_log("achievements: cannot read %s, nothing will be written to it", path);
        return false;
    }
    char *text = malloc(RR_ACH_FILE_LIMIT + 2);
    size_t size = text ? fread(text, 1, RR_ACH_FILE_LIMIT + 1, file) : 0;
    bool error = !text || ferror(file);
    fclose(file);
    if (error || size > RR_ACH_FILE_LIMIT) {
        free(text);
        state.bad = true;
        shim_log("achievements: %s is %s, starting empty and keeping it as .bad", path,
                 error ? "unreadable" : "too large");
        return false;
    }
    text[size] = 0;
    bool ok = parse(text, size);
    free(text);
    if (!ok) {
        RRAchievementSwitch kept = state.value;
        bool flag = state.test_flag, switches = state.test_switches;
        char saved[sizeof state.path];
        memcpy(saved, state.path, sizeof saved);
        rr_ach_reset();
        memcpy(state.path, saved, sizeof saved);
        state.value = kept;
        state.test_flag = flag;
        state.test_switches = switches;
        state.bad = true;
        shim_log("achievements: %s could not be read as achievements, starting empty and keeping it as .bad", path);
        return false;
    }
    shim_log("achievements: %d of %d unlocked from %s", rr_ach_unlocked_count(), RR_ACH_COUNT, path);
    return true;
}

typedef struct Text {
    char *data;
    size_t length, capacity;
    bool failed;
} Text;

static void put(Text *text, const char *value)
{
    size_t length = strlen(value);
    if (text->failed) return;
    if (text->length + length + 1 > text->capacity) {
        size_t capacity = text->capacity ? text->capacity * 2 : 4096;
        while (capacity < text->length + length + 1) capacity *= 2;
        char *grown = realloc(text->data, capacity);
        if (!grown) {
            text->failed = true;
            return;
        }
        text->data = grown;
        text->capacity = capacity;
    }
    memcpy(text->data + text->length, value, length + 1);
    text->length += length;
}

static void put_line(Text *text, const char *value)
{
    put(text, value);
    put(text, "\n");
}

static void put_extras(Text *text, const char *section)
{
    for (size_t i = 0; i < state.extra_count; ++i)
        if (!strcmp(state.extras[i].section, section)) put_line(text, state.extras[i].line);
}

static bool set_aside(void)
{
    char bad[sizeof state.path + 8];
    for (int n = 1; n < 100; ++n) {
        if (n == 1) snprintf(bad, sizeof bad, "%s.bad", state.path);
        else snprintf(bad, sizeof bad, "%s.bad%d", state.path, n);
        FILE *exists = fopen(bad, "rb");
        if (exists) {
            fclose(exists);
            continue;
        }
        if (!rename(state.path, bad)) {
            shim_log("achievements: kept the unreadable file as %s", bad);
            return true;
        }
        return false;
    }
    return false;
}

bool rr_ach_save(void)
{
    if (!state.path[0] || state.blocked) return false;
    if (state.bad) {
        FILE *exists = fopen(state.path, "rb");
        if (exists) {
            fclose(exists);
            if (!set_aside()) {
                state.blocked = true;
                shim_log("achievements: could not keep a .bad copy of %s, so it is left alone", state.path);
                return false;
            }
        }
        state.bad = false;
    }
    Text text = {0};
    char line[RR_ACH_LINE_LIMIT + 64];
    put_line(&text, "; rr95 achievements for everyone who plays on this PC. Delete this file to start over.");
    put_line(&text, "[Achievements]");
    put_line(&text, "version = 1");
    for (int i = 0; i < RR_ACH_COUNT; ++i) {
        if (!state.unlocked[i]) continue;
        snprintf(line, sizeof line, "%s = %s", rr_achievement_defs[i].id, state.date[i][0] ? state.date[i] : "yes");
        put_line(&text, line);
    }
    put_extras(&text, "Achievements");
    put_line(&text, "");
    put_line(&text, "[Big Game]");
    char list[64] = "";
    for (int i = 1; i <= RR_ACH_CHARACTERS; ++i) {
        if (!((state.champions >> i) & 1)) continue;
        size_t used = strlen(list);
        snprintf(list + used, sizeof list - used, "%s%d", used ? ", " : "", i);
    }
    snprintf(line, sizeof line, "champions = %s", list);
    put_line(&text, trim(line));
    put_extras(&text, "Big Game");
    for (size_t i = 0; i < state.extra_count; ++i) {
        const char *section = state.extras[i].section;
        if (!strcmp(section, "Achievements") || !strcmp(section, "Big Game")) continue;
        bool first = true;
        for (size_t k = 0; k < i; ++k)
            if (!strcmp(state.extras[k].section, section)) first = false;
        if (!first) continue;
        put_line(&text, "");
        put_extras(&text, section);
    }
    if (text.failed) {
        free(text.data);
        return false;
    }
    char error[256];
    RRStatus status = rr_settings_write_file(state.path, text.data, text.length, error, sizeof error);
    free(text.data);
    if (status != RR_OK) shim_log("achievements: could not save (%s)", error);
    return status == RR_OK;
}

void rr_ach_set_switch(RRAchievementSwitch value)
{
    if (value < 0 || value >= RR_ACH_SWITCH_COUNT) value = RR_ACH_ON;
    state.value = value;
    if (value != RR_ACH_ON) {
        state.count = state.head = 0;
        state.showing = false;
    }
    if (value == RR_ACH_OFF) memset(state.streak, 0, sizeof state.streak);
}

static void stamp(char *out, size_t size)
{
    time_t now = time(NULL);
    struct tm *local = localtime(&now);
    if (!local || !strftime(out, size, "%Y-%m-%d %H:%M", local)) snprintf(out, size, "%s", "");
}

static void enqueue(int id)
{
    if (state.value != RR_ACH_ON) return;
    if (state.count == RR_ACH_QUEUE) return;
    state.queue[(state.head + state.count++) % RR_ACH_QUEUE] = id;
}

static bool mark(int id)
{
    if (id < 0 || id >= RR_ACH_COUNT || state.unlocked[id]) return false;
    state.unlocked[id] = true;
    stamp(state.date[id], sizeof state.date[id]);
    shim_log("achievements: unlocked %s", rr_achievement_defs[id].id);
    enqueue(id);
    return true;
}

static void cascade(void)
{
    if (masters() == RR_ACH_COURSES) mark(RR_ACH_THRASH_CHAMPION);
    if (champion_count() == RR_ACH_CHARACTERS) mark(RR_ACH_EVERY_FACE);
    bool all = true;
    for (int i = 0; i < RR_ACH_COUNT; ++i)
        if (i != RR_ACH_LEGEND && !state.unlocked[i]) all = false;
    if (all) mark(RR_ACH_LEGEND);
}

static void unlock(int id)
{
    if (mark(id)) {
        cascade();
        rr_ach_save();
    }
}

static bool tracking(void) { return state.value != RR_ACH_OFF; }

bool rr_ach_counts(const RRRaceFacts *facts)
{
    if (!facts || !tracking() || facts->demo || facts->cheats || facts->network) return false;
    if (facts->mode != RR_ACH_MODE_THRASH && facts->mode != RR_ACH_MODE_BIG_GAME) return false;
    return !state.test_switches || state.test_flag;
}

void rr_ach_race_begin(const RRRaceFacts *facts)
{
    state.race_open = facts != NULL;
    state.race = facts ? *facts : (RRRaceFacts){0};
}

void rr_ach_race_cheated(void)
{
    if (state.race_open) state.race.cheats = true;
}

static int master_for(int course)
{
    for (int i = 0; i < RR_ACH_COUNT; ++i)
        if (rr_achievement_defs[i].course == course) return i;
    return -1;
}

static void thrash_sitting(bool counts, int outcome)
{
    int course = state.race.course, level = state.race.level;
    if (course < 1 || course > RR_ACH_COURSES) return;
    int *streak = &state.streak[course];
    if (!counts || outcome != RR_ACH_OUTCOME_CLEAR) *streak = 0;
    else if (level == *streak) ++*streak;
    else *streak = level == 0 ? 1 : 0;
    shim_log("achievements: thrash sitting on course %d at %d of %d levels", course, *streak, RR_ACH_LEVELS);
    if (*streak == RR_ACH_LEVELS) {
        *streak = 0;
        unlock(master_for(course));
    }
}

void rr_ach_race_end(int outcome, int place)
{
    if (!state.race_open) return;
    state.race_open = false;
    bool counts = rr_ach_counts(&state.race);
    if (state.race.mode == RR_ACH_MODE_THRASH && tracking()) thrash_sitting(counts, outcome);
    if (!counts) return;
    bool first = outcome == RR_ACH_OUTCOME_CLEAR && place == 0;
    if (!first) return;
    if (state.race.riders >= RR_ACH_CROWD) unlock(RR_ACH_CROWD_CONTROL);
    if (state.race.level == RR_ACH_LAST_LEVEL && state.race.cop_frequency == RR_ACH_COP_LOTS &&
        state.race.cop_aggression == RR_ACH_MEAN && state.race.rider_aggression == RR_ACH_MEAN)
        unlock(RR_ACH_MOST_WANTED);
}

void rr_ach_game_beaten(int mode, int character, bool demo, bool cheats, bool network)
{
    /* The keys may have been relocked between the final race and the credits. */
    if (state.race.mode == mode && state.race.character == character && state.race.cheats) return;
    RRRaceFacts facts = {.mode = mode, .demo = demo, .cheats = cheats, .network = network};
    if (mode != RR_ACH_MODE_BIG_GAME || !rr_ach_counts(&facts)) return;
    bool changed = character >= 1 && character <= RR_ACH_CHARACTERS && !((state.champions >> character) & 1);
    if (changed) state.champions |= 1u << character;
    bool unlocked = mark(RR_ACH_BIG_GAME_CHAMPION);
    if (changed || unlocked) {
        cascade();
        rr_ach_save();
    }
}

void rr_ach_mode_change(int mode)
{
    if (mode != RR_ACH_MODE_THRASH) memset(state.streak, 0, sizeof state.streak);
    if (mode != state.race.mode) rr_ach_race_begin(NULL);
}

bool rr_ach_force(const char *event)
{
    if (!event) return false;
    if (!strncmp(event, "champion", 8)) {
        int character = atoi(event + 8 + (event[8] == ':'));
        if (character < 1 || character > RR_ACH_CHARACTERS) return false;
        state.champions |= 1u << character;
        cascade();
        rr_ach_save();
        return true;
    }
    int id = rr_ach_find(event);
    if (id < 0) return false;
    unlock(id);
    return true;
}

int rr_ach_queue_length(void) { return state.count; }

bool rr_ach_toast(uint64_t now_ms, bool paused, RRAchievementToast *out)
{
    if (paused) {
        state.showing = false;
        return false;
    }
    if (!state.showing) {
        if (!state.count || now_ms < state.gap_until) return false;
        state.showing = true;
        state.shown_at = now_ms;
        ++state.serial;
    }
    uint64_t t = now_ms - state.shown_at, total = RR_ACH_FADE_IN_MS + RR_ACH_HOLD_MS + RR_ACH_FADE_OUT_MS;
    if (t >= total) {
        state.head = (state.head + 1) % RR_ACH_QUEUE;
        --state.count;
        state.showing = false;
        state.gap_until = now_ms + RR_ACH_GAP_MS;
        return false;
    }
    if (out) {
        out->id = state.queue[state.head];
        out->more = state.count - 1 >= 2 ? state.count - 1 : 0;
        out->serial = state.serial;
        if (t < RR_ACH_FADE_IN_MS) {
            double f = (double)t / RR_ACH_FADE_IN_MS, ease = 1 - (1 - f) * (1 - f) * (1 - f);
            out->opacity = (uint8_t)(f * 255);
            out->slide = (float)(1 - ease);
        } else if (t < RR_ACH_FADE_IN_MS + RR_ACH_HOLD_MS) {
            out->opacity = 255;
            out->slide = 0;
        } else {
            out->opacity = (uint8_t)((double)(total - t) * 255 / RR_ACH_FADE_OUT_MS);
            out->slide = 0;
        }
    }
    return true;
}

RRToastRect rr_ach_toast_rect(int32_t picture_x, int32_t picture_y, uint32_t picture_width, uint32_t picture_height)
{
    double unit = (picture_height < 1440 ? picture_height : 1440) / 480.0;
    if (unit * (268 + 24) > picture_width) unit = picture_width / (268.0 + 24);
    RRToastRect rect;
    rect.width = (int32_t)(268 * unit + 0.5);
    rect.height = (int32_t)(58 * unit + 0.5);
    int32_t margin = (int32_t)(12 * unit + 0.5);
    rect.x = picture_x + (int32_t)picture_width - margin - rect.width;
    rect.y = picture_y + margin;
    return rect;
}

bool rr_ach_toast_inside(RRToastRect toast, int32_t picture_x, int32_t picture_y, uint32_t picture_width,
                         uint32_t picture_height)
{
    return toast.width > 0 && toast.height > 0 && toast.x >= picture_x && toast.y >= picture_y &&
           toast.x + toast.width <= picture_x + (int32_t)picture_width &&
           toast.y + toast.height <= picture_y + (int32_t)picture_height;
}

static const char *const switch_names[RR_ACH_SWITCH_COUNT] = {"on", "quiet", "off"};

const char *rr95_achievements_switch_name(RRAchievementSwitch value)
{
    return value >= 0 && value < RR_ACH_SWITCH_COUNT ? switch_names[value] : "on";
}

static RRStatus put_switch(RRSettingsKey *key, RRAchievementSwitch value)
{
    return rr_feature_value_put(key, "RR95Achievements", (uint32_t)value, false);
}

static bool folder_of(const char *settings_path, char *out, size_t size)
{
    if (!settings_path || !*settings_path) return false;
    if (snprintf(out, size, "%s", settings_path) >= (int)size) return false;
    char *slash = strrchr(out, '\\'), *other = strrchr(out, '/');
    if (other > slash) slash = other;
    if (slash) slash[1] = 0;
    else out[0] = 0;
    return true;
}

bool rr95_achievements_startup(RRSettings *settings, const char *settings_path, const char *file)
{
    store = settings;
    RRAchievementSwitch value = RR_ACH_ON;
    if (settings) {
        RRSettingsKey *key = NULL;
        if (rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) == RR_OK) {
            uint32_t stored = 0;
            RRStatus found = rr_feature_choice_get(key, "RR95Achievements", RR_ACH_SWITCH_COUNT, &stored);
            if (found == RR_ERROR_NOT_FOUND) {
                if (put_switch(key, RR_ACH_ON) == RR_OK) rr_settings_flush(settings);
            } else if (found == RR_OK) {
                value = (RRAchievementSwitch)stored;
            } else {
                shim_log("achievements: unreadable setting, using on");
            }
            rr_settings_close_key(key);
        }
    }
    rr_ach_set_switch(value);
    char path[1024];
    if (file && *file) {
        if (snprintf(path, sizeof path, "%s", file) >= (int)sizeof path) return false;
    } else {
        if (!folder_of(settings_path, path, sizeof path - 32)) return false;
        strcat(path, "achievements.ini");
    }
    rr_ach_open(path);
    rr_ach_set_switch(value);
    shim_log("achievements: %s, file %s", switch_names[value], path);
    return true;
}

void rr95_achievements_shutdown(void)
{
    store = NULL;
}

bool rr95_achievements_select(RRAchievementSwitch value)
{
    if (!store || value < 0 || value >= RR_ACH_SWITCH_COUNT) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = put_switch(key, value);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) {
        put_switch(key, state.value);
        rr_settings_close_key(key);
        shim_log("achievements: could not save the switch (status %d)", (int)status);
        return false;
    }
    rr_settings_close_key(key);
    rr_ach_set_switch(value);
    shim_log("achievements: switch %s", switch_names[value]);
    return true;
}
