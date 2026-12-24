// English (default). One string per line; to add a language, copy this file.
// The Makefile reads the S_BANNER_* lines: no quotes or $ in them.
#pragma once
#define S_BANNER_TITLE       "My Games"
#define S_BANNER_SUBTITLE    "Cover art menu"
#define S_BANNER_AUTHOR        "made for R4"

// Card scan
#define S_READING               "Reading the card"
#define S_ONE_GAME             "1 game found"
#define S_N_GAMES             "%d games found"

// Cover preparation
#define S_COVERS               "Preparing covers"
#define S_COVERS_COUNT         "%d of %d"
#define S_COVERS_HINT          "Happens only once.  B  Skip"
#define S_COVER_BAD           "Bad cover file"

// Tabs and footer
#define S_ALL               "All"
#define S_FAVORITES           "Favorites"
#define S_EMULATORS          "Emulators"
#define S_PLAY               "Play"
#define S_OPEN               "Open"
#define S_FAVORITE            "Favorite"
#define S_FILTER             "Filter"
#define S_NO_FAVORITES       "No favorites yet"
#define S_NO_FAVORITES_HINT  "Press Y on a game to add it."
#define S_NO_GAMES           "No DS games yet"
#define S_NO_GAMES_HINT      "Put .nds files in the games folder."
#define S_NO_EMULATORS       "No emulators yet"
#define S_NO_EMULATORS_HINT  "Use /emu/nes, /emu/gb or /emu/gba."

// Message box
#define S_BUTTONS_CONTINUE    "B  Back      A  Open anyway"
#define S_BUTTON_OK            "A  OK"
#define S_LOADER_T             "Missing _pico folder"
#define S_LOADER_1             "Copy the _pico folder from the"
#define S_LOADER_2             "package to the SD root and retry."
#define S_ENCRYPTED_T           "This dump is encrypted"
#define S_ENCRYPTED_1           "Your DS ARM7 BIOS is missing at"
#define S_ENCRYPTED_2           "/_pico/biosnds7.rom. Without it"
#define S_ENCRYPTED_3           "the game will likely hang on black."
#define S_NAME_T              "Name too long"
#define S_NAME_1              "Shorten the file name or the"
#define S_NAME_2              "names of its folders."
#define S_READ_T               "Could not read the game"
#define S_READ_1               "Check that the file is still"
#define S_READ_2               "on the SD card."

// Full screens
#define S_SD_T                "SD card not readable"
#define S_SD_1                "Format the card as FAT32 and copy"
#define S_SD_2                "the menu files again."
#define S_EMPTY_T             "No games here"
#define S_EMPTY_1             "Put your .nds files in the \"games\""
#define S_EMPTY_2             "folder of the SD card and covers in"
#define S_EMPTY_3             "the \"covers\" folder. Then press A."
