# Rhapsody no Panasonic CF-27

Projeto para levar o Rhapsody Developer Release 2 para Intel (Apple, 1998) a um Panasonic Toughbook CF-27: cor em 800x600, som, rede, USB e programas de Mac 68k. Tudo o que for possível é testado antes no 86Box.

![Rhapsody DR2 com o driver de vídeo deste projeto](docs/img/dr2-driver-proprio.png)

## Situação

Tudo abaixo funciona no 86Box, junto, na mesma máquina. **Em 26/12/2026, o Rhapsody partiu pela primeira vez no CF-27**, ao lado do Windows XP e do 98.

| No CF-27 | Situação |
|---|---|
| Partida pelo menu, a partir da terceira partição | funciona, com GRUB4DOS |
| Tela de entrada e área de trabalho em cores | funciona |
| Controlador USB | funciona; um pendrive foi detectado, mas o sistema não lê FAT |
| [Rede pela USB](usb/README.md) com um Raspberry Pi Zero (RNDIS) | uma página do Pi abriu no Links; sites externos ainda não confirmados |
| Som, cartão 3Com, PPP, SSH, HTTPS e programas de Mac 68k | falta testar |

A gravação no disco e o carregador que parte depois dos 8,4 GB, usados nesse teste, ainda não estão neste repositório.

**Cuidado:** com um pendrive FAT ligado, o Rhapsody oferece "Initialize", que apaga o pendrive. Escolha "Eject".

### Partes

| Parte | O que faz |
|---|---|
| [Vídeo](video) | 800x600 com cores pela BIOS da placa (VBE 2.0) |
| [Som](sound) | Yamaha YMF744, reprodução |
| [USB](usb) | teclado, mouse, hub, rede (RNDIS) e pendrive (sem ler FAT) |
| [Rede](docs/REDE.md) | cartão 3Com 3C589D, DHCP e DNS |
| [Internet discada](ppp) | PPP pela porta serial |
| [SSH](ssh) e [HTTPS](tls) | cliente Dropbear e TLS 1.2 |
| [Navegador](browser) | Links gráfico com barra nativa, HTTPS e imagens, sem JavaScript; também em [repositório próprio](https://github.com/eliel9012/links-rhapsody) |
| [Programas de Mac 68k](mac68k) | Basilisk II numa janela, com Mac OS 8.1, internet e som; precisa da sua ROM e do seu CD |
| [Ao lado do Windows](docs/AO-LADO-DO-WINDOWS.md) | partir de uma partição, pelo menu do Windows XP; este caminho só foi ensaiado no 86Box |

![Wikipédia no Rhapsody](docs/img/links-wikipedia.png)

![ClarisWorks no Mac OS 8.1, dentro do Rhapsody](docs/img/mac68k-clarisworks.png)

## Guias

- [Instalar no 86Box e pôr os drivers](docs/INSTALAR.md)
- [Hardware do CF-27](docs/HARDWARE.md)
- [Compilar e depurar na DR2](docs/DESENVOLVER.md)
- [O que há na DR2](docs/DR2.md)
- [Plano por fases](docs/plans/PLANO.md)

## O que não está aqui

Este repositório não contém mídia da Apple, ROMs nem imagens de disco. Você precisa das suas próprias cópias, em `media/`.

`tools/ufs.py` lista e lê arquivos do CD da DR2 num computador atual, sem gravar nele:

    python3 -I tools/ufs.py media/rhapsody_dr2_x86.iso 0xa0000 ls /
