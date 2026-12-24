// Portuguese. One string per line; to add a language, copy this file.
// The Makefile reads the S_BANNER_* lines: no quotes or $ in them.
#pragma once
#define S_BANNER_TITLE       "Meus Jogos"
#define S_BANNER_SUBTITLE    "Menu com capas"
#define S_BANNER_AUTHOR        "feito para R4"

// Card scan
#define S_READING               "Lendo o cartão"
#define S_ONE_GAME             "1 jogo encontrado"
#define S_N_GAMES             "%d jogos encontrados"

// Cover preparation
#define S_COVERS               "Preparando as capas"
#define S_COVERS_COUNT         "%d de %d"
#define S_COVERS_HINT          "Só acontece uma vez.  B  Pular"
#define S_COVER_BAD           "Capa não abriu"

// Tabs and footer
#define S_ALL               "Todos"
#define S_FAVORITES           "Favoritos"
#define S_EMULATORS          "Emuladores"
#define S_PLAY               "Jogar"
#define S_OPEN               "Abrir"
#define S_FAVORITE            "Favorito"
#define S_FILTER             "Filtrar"
#define S_NO_FAVORITES       "Nenhum favorito ainda"
#define S_NO_FAVORITES_HINT  "Aperte Y em um jogo para marcar."
#define S_NO_GAMES           "Nenhum jogo de DS"
#define S_NO_GAMES_HINT      "Coloque os .nds na pasta games."
#define S_NO_EMULATORS       "Nenhum emulador ainda"
#define S_NO_EMULATORS_HINT  "Use /emu/nes, /emu/gb ou /emu/gba."

// Message box
#define S_BUTTONS_CONTINUE    "B  Voltar      A  Abrir mesmo assim"
#define S_BUTTON_OK            "A  Entendi"
#define S_LOADER_T             "Falta a pasta _pico"
#define S_LOADER_1             "Copie a pasta _pico do pacote para"
#define S_LOADER_2             "a raiz do cartão SD e tente de novo."
#define S_ENCRYPTED_T           "Este dump está cifrado"
#define S_ENCRYPTED_1           "Falta a BIOS ARM7 do seu DS em"
#define S_ENCRYPTED_2           "/_pico/biosnds7.rom. Sem ela o jogo"
#define S_ENCRYPTED_3           "deve travar na tela preta."
#define S_NAME_T              "Nome comprido demais"
#define S_NAME_1              "Encurte o nome do arquivo ou"
#define S_NAME_2              "das pastas onde ele está."
#define S_READ_T               "Não consegui ler o jogo"
#define S_READ_1               "Confira se o arquivo ainda está"
#define S_READ_2               "no cartão SD."

// Full screens
#define S_SD_T                "Cartão SD não lido"
#define S_SD_1                "Formate o cartão em FAT32 e copie"
#define S_SD_2                "os arquivos do menu outra vez."
#define S_EMPTY_T             "Nenhum jogo aqui"
#define S_EMPTY_1             "Coloque seus arquivos .nds na pasta"
#define S_EMPTY_2             "\"games\" do cartão SD e as capas na pasta"
#define S_EMPTY_3             "\"covers\". Depois aperte A."

// Folder on the card that holds the cover images
#define S_DIR_COVERS          "/covers"
