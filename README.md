# Rhapsody no Panasonic CF-27

Projeto para levar o Rhapsody Developer Release 2 para Intel (Apple, 1998) a um Panasonic Toughbook CF-27: cor em 800x600, som, rede, USB e programas de Mac 68k. Tudo o que for possível é testado antes no 86Box.

- [Plano por fases](docs/plans/PLANO.md)
- [Hardware do CF-27](docs/HARDWARE.md)
- [Como instalar no 86Box](docs/INSTALAR.md)
- [O que há na DR2](docs/DR2.md)

Situação: a DR2 está instalada e inicia em cores no 86Box; o assistente inicial ainda não foi concluído. Nada foi testado ainda no notebook.

![Rhapsody DR2 em 800x600](docs/img/dr2-800x600-cor.png)

Este repositório não contém mídia da Apple, ROMs nem imagens de disco. Você precisa das suas próprias cópias, em `media/`.

`tools/ufs.py` lista e lê arquivos do CD da DR2 num computador atual, sem gravar nele:

    python3 -I tools/ufs.py media/rhapsody_dr2_x86.iso 0xa0000 ls /
