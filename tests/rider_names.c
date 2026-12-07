#include "../src/features/rider_names.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static RRRiderNames names;
static char folder[MAX_PATH];

static int parse(const char *text)
{
    return rr_rider_names_parse(text, strlen(text), NULL, 0, &names);
}

static void test_lines(void)
{
    CHECK(parse("Blaze\nRusty\n") == 2);
    CHECK(!strcmp(names.names[0], "Blaze") && !strcmp(names.names[1], "Rusty"));
    CHECK(parse("Blaze\r\nRusty\r\n\r\n\r\nTorch") == 3);
    CHECK(!strcmp(names.names[2], "Torch"));
    CHECK(parse("Blaze\rRusty\r") == 2);
    CHECK(parse("   Mad   Dog  \t\n\t Big\tAl \n") == 2);
    CHECK(!strcmp(names.names[0], "Mad Dog") && !strcmp(names.names[1], "Big Al"));
    CHECK(parse("\xef\xbb\xbf" "Blaze\n") == 1 && !strcmp(names.names[0], "Blaze"));
    CHECK(parse("") == 0 && names.repeats == 0);
    CHECK(parse("\n\r\n \t \n") == 0);
    CHECK(rr_rider_names_parse(NULL, 5, NULL, 0, &names) == 0);
    CHECK(rr_rider_names_parse("Blaze\0Rusty", 11, NULL, 0, &names) == 1 && !strcmp(names.names[0], "BlazeRusty"));
    CHECK(parse("\x01\x02\x7f\x1b\n") == 0);
}

static void test_text_encoding(void)
{
    CHECK(parse("Zo\xc3\xab\n") == 1 && !strcmp(names.names[0], "Zo\xeb"));
    CHECK(parse("O\xe2\x80\x99Toole\n") == 1 && !strcmp(names.names[0], "O\x92Toole"));
    CHECK(parse("Ace \xf0\x9f\x98\x80\n") == 1 && !strcmp(names.names[0], "Ace ?"));
    CHECK(parse("Zo\xeb\nJ\xf6rg\xe9\n") == 2 && !strcmp(names.names[0], "Zo\xeb") && !strcmp(names.names[1], "J\xf6rg\xe9"));
    CHECK(parse("Ace\xc3") == 1 && !strcmp(names.names[0], "Ace\xc3"));
    CHECK(parse("Ace\xc2\x85\n") == 1 && !strcmp(names.names[0], "Ace"));
}

static void test_repeats(void)
{
    const char *taken[] = {"Axle", NULL, "Pearl"};
    const char *list = "axle\nBlaze\nPEARL\nblaze\nRusty\n";
    CHECK(rr_rider_names_parse(list, strlen(list), taken, 3, &names) == 2);
    CHECK(names.repeats == 3);
    CHECK(!strcmp(names.names[0], "Blaze") && !strcmp(names.names[1], "Rusty"));
    CHECK(rr_rider_names_same("Zo\xeb", "ZO\xcb"));
    CHECK(!rr_rider_names_same("Blaze", "Blazer"));
    CHECK(!rr_rider_names_same("Blazer", "Blaze"));
    CHECK(!rr_rider_names_same(NULL, "Blaze"));
}

static void test_length(void)
{
    CHECK(parse("Abcdefghijklmnopqrstuvwxyz\n") == 1 && !strcmp(names.names[0], "Abcdefghijklmnopqrs"));
    CHECK(parse("Abcdefghijklmnopqr stuv\n") == 1 && !strcmp(names.names[0], "Abcdefghijklmnopqr"));
    CHECK(parse("Abcdefghijklmnopq rstuv\n") == 1 && !strcmp(names.names[0], "Abcdefghijklmnopq r"));
    CHECK(strlen(names.names[0]) == RR_RIDER_NAME_CHARS);
    static char many[400 * 8];
    many[0] = 0;
    for (int i = 0; i < 400; ++i) sprintf(many + strlen(many), "N%03d\n", i);
    CHECK(parse(many) == RR_RIDER_NAMES_MAX);
    CHECK(!strcmp(names.names[RR_RIDER_NAMES_MAX - 1], "N249"));
}

static void write_file(const char *path, const char *data, size_t length)
{
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (!file) return;
    CHECK(fwrite(data, 1, length, file) == length);
    fclose(file);
}

static void test_files(void)
{
    char path[MAX_PATH + 32];
    snprintf(path, sizeof path, "%s\\missing.txt", folder);
    DeleteFileA(path);
    CHECK(rr_rider_names_load(path, NULL, 0, &names) == -1 && names.count == 0);
    CHECK(rr_rider_names_load(NULL, NULL, 0, &names) == -1);
    CHECK(rr_rider_names_load(folder, NULL, 0, &names) <= 0);
    snprintf(path, sizeof path, "%s\\empty.txt", folder);
    write_file(path, "", 0);
    CHECK(rr_rider_names_load(path, NULL, 0, &names) == 0);
    size_t size = RR_RIDER_NAMES_FILE_BYTES + 5000;
    char *big = malloc(size);
    CHECK(big != NULL);
    if (!big) return;
    memset(big, 'x', size);
    snprintf(path, sizeof path, "%s\\one-line.txt", folder);
    write_file(path, big, size);
    CHECK(rr_rider_names_load(path, NULL, 0, &names) == 0);
    for (size_t i = 0; i + 8 <= size; i += 8) {
        char line[9];
        snprintf(line, sizeof line, "R%06u\n", (unsigned)(i / 8));
        memcpy(big + i, line, 8);
    }
    snprintf(path, sizeof path, "%s\\long.txt", folder);
    write_file(path, big, size);
    CHECK(rr_rider_names_load(path, NULL, 0, &names) == RR_RIDER_NAMES_MAX);
    CHECK(!strcmp(names.names[RR_RIDER_NAMES_MAX - 1], "R000249"));
    memset(big, ' ', size);
    memcpy(big + 10, "Blaze", 5);
    memcpy(big + RR_RIDER_NAMES_FILE_BYTES - 8, "\nZed\nPartial\n", 13);
    write_file(path, big, size);
    CHECK(rr_rider_names_load(path, NULL, 0, &names) == 2);
    CHECK(!strcmp(names.names[0], "Blaze") && !strcmp(names.names[1], "Zed"));
    for (size_t i = 0; i < size; ++i) big[i] = (char)(rand() & 0xff);
    write_file(path, big, size);
    int garbage = rr_rider_names_load(path, NULL, 0, &names);
    CHECK(garbage >= 0 && garbage <= RR_RIDER_NAMES_MAX);
    for (int i = 0; i < names.count; ++i) CHECK(strlen(names.names[i]) <= RR_RIDER_NAME_CHARS && names.names[i][0] != ' ');
    free(big);
    static const char *const made[] = {"empty.txt", "one-line.txt", "long.txt"};
    for (size_t i = 0; i < sizeof made / sizeof *made; ++i) {
        snprintf(path, sizeof path, "%s\\%s", folder, made[i]);
        DeleteFileA(path);
    }
    RemoveDirectoryA(folder);
}

static void test_starter(const char *starter)
{
    CHECK(!strcmp(RR95_RIDER_NAMES_FILE, "rr95data/NAMES.TXT"));
    CHECK(rr_rider_names_load(starter, NULL, 0, &names) == 237);
    CHECK(names.repeats == 0);
    for (int i = 0; i < names.count; ++i) {
        size_t length = strlen(names.names[i]);
        CHECK(length >= 2 && length <= 10);
        for (size_t c = 0; c < length; ++c) CHECK(names.names[i][c] >= ' ' && names.names[i][c] < 0x7f);
    }
}

int main(int argc, char **argv)
{
    snprintf(folder, sizeof folder, "%s", argc > 1 ? argv[1] : "rider-names");
    CreateDirectoryA(folder, NULL);
    test_lines();
    test_text_encoding();
    test_repeats();
    test_length();
    test_files();
    if (argc > 2) test_starter(argv[2]);
    if (failures) fprintf(stderr, "%d rider name checks failed\n", failures);
    return failures != 0;
}
