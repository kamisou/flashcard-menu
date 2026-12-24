# Menu com capas para R4

Menu de jogos para Nintendo DS, feito para o flashcard R4 SDHC Gold Pro (r4isdhc.com, 2014 em diante). As capas passam em carrossel na tela de cima e a lista, tocável, fica na de baixo.

![Prévia com jogos fictícios](docs/previa.png)

**Estado:** testado só no emulador melonDS, com um programa de teste. Falta testar no cartão, com jogos comerciais e com o `r4.dat`.

## Instalar

Siga o [INSTALAR.txt](INSTALAR.txt). Os arquivos prontos estão em `cartao-sd/`. Não use em outro modelo de R4: o motor errado pode danificar o cartão.

## Compilar

Precisa só do Docker. O resultado é `BOOT.nds`; copie para o cartão como `BOOT.NDS`.

```sh
./compilar.sh
```

Para refazer fontes, texturas e ícone (Python com Pillow): `python3 tools/gera_recursos.py tools/Nunito.ttf`

## Código

| Arquivo | Função |
| --- | --- |
| `arm9/source/main.c` | Lista, botões, toque e mensagens |
| `arm9/source/vitrine.c` | Carrossel 3D |
| `arm9/source/biblioteca.c` | Busca dos jogos, índice e favoritos |
| `arm9/source/capas.c`, `png.arm.c` | Leitura, redução e cache das capas |
| `arm9/source/abrir.c` | Passagem do jogo ao Pico Loader |
| `arm7/source/main.c` | Entrada, relógio e partida no ARM7 |

## Créditos

[Pico Loader](https://github.com/LNH-team/pico-loader) 1.7.1 (inicia os jogos), [nds-miniboot](https://github.com/asiekierka/nds-miniboot) (`r4.dat`), [BlocksDS](https://blocksds.skylyrac.net), stb_image (alterado), pngle, miniz e a fonte Nunito. Licenças em `licencas/`.
