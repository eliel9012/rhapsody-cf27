# Rhapsody no Panasonic CF-27

Projeto para levar o Rhapsody Developer Release 2 para Intel (Apple, 1998) a um Panasonic Toughbook CF-27: cor em 800x600, som, rede, USB e programas de Mac 68k. Tudo o que for possível é testado antes no 86Box.

![Rhapsody DR2 com o driver de vídeo deste projeto](docs/img/dr2-driver-proprio.png)

## Situação

Tudo abaixo funciona no 86Box, junto, na mesma máquina. **Nada foi testado ainda no CF-27.**

| Parte | O que faz |
|---|---|
| [Vídeo](video) | 800x600 com cores pela BIOS da placa (VBE 2.0) |
| [Som](sound) | Yamaha YMF744, reprodução |
| [USB](usb) | teclado, mouse, hub e pendrive (sem ler FAT) |
| [Rede](docs/REDE.md) | cartão 3Com 3C589D, DHCP e DNS |
| [Internet discada](ppp) | PPP pela porta serial |
| [SSH](ssh) e [HTTPS](tls) | cliente Dropbear e TLS 1.2 |
| [Navegador](browser) | Links gráfico com barra nativa, HTTPS e imagens, sem JavaScript; também em [repositório próprio](https://github.com/eliel9012/links-rhapsody) |
| [Programas de Mac 68k](mac68k) | Basilisk II numa janela, com Mac OS 8.1, internet e som; precisa da sua ROM e do seu CD |
| [Ao lado do Windows](docs/AO-LADO-DO-WINDOWS.md) | partir de uma partição, pelo menu do Windows XP; ensaiado no 86Box |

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
