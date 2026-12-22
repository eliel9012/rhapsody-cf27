# Panasonic Toughbook CF-27EJ6K3EE

Nada aqui foi lido ainda no aparelho do projeto. "Modelo" = fonte cita o EJ6K3EE; "família" = outro CF-27 Pentium II.

| Item | Valor | Origem | Confiança |
|---|---|---|---|
| CPU | Mobile Pentium II 300 MHz, 256 KB L2 | modelo [1][2] | alta |
| Chipset | Intel 440BX (8086:7190/7192) + PIIX4 (7110/7111/7112/7113) | modelo [1], família [3] | alta |
| BIOS | Phoenix; F2 abre o Setup | modelo [1], família [4] | média |
| RAM | 128 MB; máximo 192 ou 256 MB | modelo [1][2], família | média |
| Tela | TFT 12,1", 800x600 | modelo [1][2] | alta |
| Vídeo | NeoMagic MagicGraph 256AV (NM2200), 10c8:0005, 2,5 MB; BARs 16 MB, 4 MB, 1 MB | modelo [1][2], IDs família [3] | alta |
| Som | Yamaha YMF744B (DS-1S), 1073:0010, AC'97 | modelo [2], IDs família [3] | alta |
| USB | PIIX4 UHCI 8086:7112, uma porta USB 1.1 | família [3][4] | alta |
| PC Card | Ricoh RL5c478 1180:0478, dois soquetes CardBus | família [3] | alta |
| Touchpad | PS/2 | família [4] | alta |
| Touchscreen | nem todos têm; controlador desconhecido | [2] | baixa |
| Modem | fontes discordam (Conexant ou Aztech) | - | desconhecido |
| Baia | disquete OU CD, nunca os dois juntos | família [4] | alta |
| Partida | disquete, disco ou CD; sem USB | família [4] | alta |
| Disco | IDE 2,5", gaveta removível, primary master | família [2][4] | alta |

Consequências:
- O som não é o do NeoMagic: um driver nm256 não serve.
- Instalar no próprio notebook exigiria disquete e CD ao mesmo tempo. O disco sai pronto do emulador.
- No Linux, vídeo, som, USB e CardBus dividem a IRQ 9. Os drivers precisam aceitar IRQ compartilhada.

Falta ler no Windows XP: IDs de hardware e recursos de vídeo, som, modem e PC Card; versão da BIOS; se há touchscreen.
No DOS do Windows 98: versão VBE e lista de modos.

[1]: https://hwmuseum.pp.ua/laptop/1973.html
[2]: http://all-tech-thoughts.blogspot.com/2010/05/linux-on-panasonic-toughbook-cf-27.html
[3]: https://devicesanddesires.wordpress.com/tag/toughbook/
[4]: https://archive.org/details/panasonic-toughbook-cf-27-pentium-ii-drivers
