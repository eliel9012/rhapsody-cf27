# USB na DR2

Driver `UHCIUSB`, para controladores UHCI como o PIIX4 do CF-27. Atende hub,
teclado, mouse e pendrive. A parte do controlador e do pendrive vem do
[SLSX](LICENSE.SLSX) (BSD de duas cláusulas). O driver consulta o controlador
de tempos em tempos, sem interrupção, e assim não disputa a IRQ 9 do notebook.

## Instalar

No Rhapsody, como root, dentro desta pasta:

```sh
make && sh install.sh
```

Reinicie. `sh install.sh remove` tira o driver da partida.

## ⚠️ Pendrives

A DR2 não lê FAT. Diante de um pendrive comum, o Workspace diz que ele é
ilegível e oferece **Initialize, que apaga tudo**. Use um pendrive vazio.
Formatar um pendrive que tem tabela de partições do DOS falha; em um disco em
branco funciona.

## Testado no 86Box, em 22/12/2026

- teclado e mouse na tela de login, direto e atrás de um hub;
- mouse USB junto com um ponteiro PS/2, como o touchpad do CF-27;
- pendrive: leitura e gravação conferidas, formatação UFS, tirar e recolocar;
- carga na partida.

## Falta

O CF-27 de verdade; botão direito; Ctrl, Alt e teclas F; repetição de teclas;
suspender e retomar. Só um pendrive por vez, e o LED do Caps Lock não acende.
