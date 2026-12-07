#ifndef RR95_BIKE_MENU_ORDER_H
#define RR95_BIKE_MENU_ORDER_H

#include "rr95/settings.h"
#include <stdbool.h>

typedef enum RRBikeShop { RR_BIKE_SHOP_RAT, RR_BIKE_SHOP_SPORT, RR_BIKE_SHOP_SUPER, RR_BIKE_SHOP_COUNT } RRBikeShop;

typedef enum RRBikeMenuOrder {
    RR_BIKE_MENU_ORDER_ORIGINAL, RR_BIKE_MENU_ORDER_LEFT_TO_RIGHT, RR_BIKE_MENU_ORDER_RIGHT_TO_LEFT,
    RR_BIKE_MENU_ORDER_COUNT
} RRBikeMenuOrder;

bool rr95_bike_menu_order_startup(RRSettings *settings);
RRBikeMenuOrder rr95_bike_menu_order_choice(RRBikeShop shop);

#endif
