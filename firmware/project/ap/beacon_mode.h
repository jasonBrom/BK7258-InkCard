#pragma once
/* 0 and 1 are also the values saved by pre-4.0.17 cards. Never migrate
 * a basic beacon to the extended, public format without local consent. */
enum { BEACON_OFF, BEACON_BASIC, BEACON_INKCARD };
