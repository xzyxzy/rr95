#include <windows.h>

#include "../src/features/lan_lobby.h"
#include "../src/compat/lan_lobby_bridge.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static RR95LanRace race(int id, const char *name, int status)
{
    RR95LanRace value;
    memset(&value, 0, sizeof value);
    value.address[4] = (uint8_t)id;
    value.level = 2;
    value.free_slots = 5;
    value.status = (uint8_t)status;
    value.mode = 1;
    value.cars = 1;
    snprintf(value.name, sizeof value.name, "%s", name);
    return value;
}

static void test_transports(void)
{
    unsigned char modem = 1, ipx = 1;
    int transport = RR95_LAN_MODEM;
    rr95_lan_transport_choices(&modem, &ipx, &transport);
    CHECK(!modem && !ipx && transport == RR95_LAN_TCPIP);
    transport = RR95_LAN_IPX;
    rr95_lan_transport_choices(NULL, NULL, &transport);
    CHECK(transport == RR95_LAN_TCPIP);
}

static void test_list(void)
{
    RR95LanList list;
    rr95_lan_list_reset(&list);
    CHECK(!rr95_lan_list_choice(&list));
    CHECK(!rr95_lan_list_move(&list, 1));
    CHECK(!rr95_lan_list_update(&list, NULL, 0));

    RR95LanRace first[3] = {race(1, "Ann", 0), race(2, "Bo", 1), race(3, "Cy", 0)};
    CHECK(rr95_lan_list_update(&list, first, 3));
    CHECK(list.count == 3 && list.selected == 0);
    CHECK(rr95_lan_list_choice(&list) == &list.races[0]);
    CHECK(!rr95_lan_list_update(&list, first, 3));
    CHECK(rr95_lan_list_move(&list, 1) && list.selected == 1);
    CHECK(!rr95_lan_list_choice(&list));
    CHECK(rr95_lan_list_move(&list, 10) && list.selected == 2);
    CHECK(!rr95_lan_list_move(&list, 1));
    CHECK(!strcmp(rr95_lan_list_choice(&list)->name, "Cy"));

    RR95LanRace newer[4] = {race(4, "Di", 0), race(1, "Ann", 0), race(2, "Bo", 1), race(3, "Cy", 0)};
    CHECK(rr95_lan_list_update(&list, newer, 4));
    CHECK(list.selected == 3 && !strcmp(list.races[list.selected].name, "Cy"));

    RR95LanRace gone[2] = {race(4, "Di", 0), race(1, "Ann", 2)};
    CHECK(rr95_lan_list_update(&list, gone, 2));
    CHECK(list.selected == 1 && !rr95_lan_list_choice(&list));
    gone[1].status = 0;
    CHECK(rr95_lan_list_update(&list, gone, 2));
    CHECK(list.selected == 1 && rr95_lan_list_choice(&list) == &list.races[1]);
    CHECK(rr95_lan_list_update(&list, NULL, 0) && list.selected == 0 && !rr95_lan_list_choice(&list));

    RR95LanRace many[RR95_LAN_MAX_RACES + 4];
    for (int i = 0; i < RR95_LAN_MAX_RACES + 4; ++i) many[i] = race(i + 10, "Rider", 0);
    rr95_lan_list_update(&list, many, RR95_LAN_MAX_RACES + 4);
    CHECK(list.count == RR95_LAN_MAX_RACES);
    CHECK(rr95_lan_list_scroll(&list, 7) == 0);
    rr95_lan_list_select(&list, 9);
    CHECK(rr95_lan_list_scroll(&list, 7) == 3);
    rr95_lan_list_select(&list, 2);
    CHECK(rr95_lan_list_scroll(&list, 7) == 2);
    rr95_lan_list_select(&list, RR95_LAN_MAX_RACES - 1);
    CHECK(rr95_lan_list_scroll(&list, 7) == RR95_LAN_MAX_RACES - 7);
    rr95_lan_list_update(&list, many, 3);
    CHECK(list.selected == 2 && rr95_lan_list_scroll(&list, 7) == 0);
}

static void test_cells(void)
{
    static char *locale[600];
    locale[386] = "Yes";
    locale[387] = "No";
    locale[409] = "Available";
    locale[410] = "Full";
    locale[411] = "Racing";
    locale[501] = "None";
    locale[502] = "Limited";
    locale[503] = "Full";
    RR95LanRace value = race(1, "Natasha", 0);
    char buffer[64];
    CHECK(!strcmp(rr95_lan_cell(&value, 0, locale, buffer, sizeof buffer), "Natasha"));
    CHECK(!strcmp(rr95_lan_cell(&value, 1, locale, buffer, sizeof buffer), "3"));
    CHECK(!strcmp(rr95_lan_cell(&value, 2, locale, buffer, sizeof buffer), "5"));
    CHECK(!strcmp(rr95_lan_cell(&value, 3, locale, buffer, sizeof buffer), "Limited"));
    CHECK(!strcmp(rr95_lan_cell(&value, 4, locale, buffer, sizeof buffer), "Yes"));
    CHECK(!strcmp(rr95_lan_cell(&value, 5, locale, buffer, sizeof buffer), "Available"));
    value.cars = 0;
    value.status = 2;
    value.mode = 2;
    CHECK(!strcmp(rr95_lan_cell(&value, 4, locale, buffer, sizeof buffer), "No"));
    CHECK(!strcmp(rr95_lan_cell(&value, 5, locale, buffer, sizeof buffer), "Racing"));
    CHECK(!strcmp(rr95_lan_cell(&value, 3, locale, buffer, sizeof buffer), "Full"));
    value.mode = 7;
    value.cars = 9;
    value.status = 3;
    CHECK(!*rr95_lan_cell(&value, 3, locale, buffer, sizeof buffer));
    CHECK(!*rr95_lan_cell(&value, 4, locale, buffer, sizeof buffer));
    CHECK(!*rr95_lan_cell(&value, 5, locale, buffer, sizeof buffer));
    CHECK(!*rr95_lan_cell(&value, 6, locale, buffer, sizeof buffer));
    CHECK(!*rr95_lan_cell(&value, 4, NULL, buffer, sizeof buffer));
    memset(value.name, 'x', sizeof value.name - 1);
    CHECK(strlen(rr95_lan_cell(&value, 0, locale, buffer, sizeof buffer)) == RR95_LAN_NAME_BYTES);
}

typedef struct Ender {
    RR95LanMessage *message;
    int result;
} Ender;

static DWORD WINAPI end_later(void *pointer)
{
    Ender *ender = pointer;
    Sleep(30);
    rr95_lan_message_finish(ender->message, ender->result);
    return 0;
}

static void test_message(void)
{
    RR95LanMessage message;
    memset(&message, 0, sizeof message);
    int result = -1;
    CHECK(!rr95_lan_message_finish(&message, 1));
    CHECK(!rr95_lan_message_done(&message, 0, &result));

    rr95_lan_message_open(&message, true, 1000);
    CHECK(!rr95_lan_message_done(&message, 1000 + 60000, &result));
    CHECK(rr95_lan_message_cancel(&message));
    CHECK(rr95_lan_message_done(&message, 1001, &result) && result == RR95_LAN_MESSAGE_CANCELED);
    CHECK(rr95_lan_message_finish(&message, 1));
    CHECK(rr95_lan_message_done(&message, 1002, &result) && result == RR95_LAN_MESSAGE_CANCELED);
    rr95_lan_message_close(&message);
    CHECK(!rr95_lan_message_finish(&message, 1));

    rr95_lan_message_open(&message, true, 2000);
    Ender ender = {&message, 1};
    HANDLE thread = CreateThread(NULL, 0, end_later, &ender, 0, NULL);
    DWORD start = GetTickCount();
    while (!rr95_lan_message_done(&message, 2001, &result) && GetTickCount() - start < 2000) Sleep(1);
    CHECK(result == 1);
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
    rr95_lan_message_close(&message);

    rr95_lan_message_open(&message, false, 5000);
    CHECK(!rr95_lan_message_cancel(&message));
    CHECK(!rr95_lan_message_done(&message, 5000 + RR95_LAN_MESSAGE_TIMEOUT_MS - 1, &result));
    CHECK(rr95_lan_message_done(&message, 5000 + RR95_LAN_MESSAGE_TIMEOUT_MS, &result) &&
          result == RR95_LAN_MESSAGE_TIMED_OUT);
    rr95_lan_message_close(&message);

    rr95_lan_message_open(&message, false, 9000);
    CHECK(rr95_lan_message_finish(&message, 2));
    CHECK(rr95_lan_message_done(&message, 9000 + RR95_LAN_MESSAGE_TIMEOUT_MS * 2, &result) && result == 2);
    rr95_lan_message_close(&message);
    rr95_lan_message_open(&message, true, 9500);
    CHECK(!rr95_lan_message_done(&message, 9500, &result));
}

int main(void)
{
    test_transports();
    test_list();
    test_cells();
    test_message();
    if (failures) {
        fprintf(stderr, "%d LAN lobby checks failed\n", failures);
        return 1;
    }
    puts("LAN lobby connection types, game list rows and selection, and the message panel's ending pass");
    return 0;
}
