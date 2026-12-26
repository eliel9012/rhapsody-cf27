# USB na DR2

Driver `UHCIUSB`, para controladores UHCI como o PIIX4 do CF-27. Atende hub,
teclado, mouse, pendrive e rede USB (RNDIS), como a de um Raspberry Pi Zero.
A parte do controlador e do pendrive vem do
[SLSX](LICENSE.SLSX) (BSD de duas cláusulas). O driver consulta o controlador
de tempos em tempos, sem interrupção, e assim não disputa a IRQ 9 do notebook.

## Instalar

No Rhapsody, como root, dentro desta pasta:

```sh
make && sh install.sh
```

Reinicie. `sh install.sh remove` tira o driver da partida.

## Rede com um Raspberry Pi Zero

O Pi precisa estar configurado como aparelho USB de rede no modo RNDIS, com um
servidor DHCP nessa interface. O cabo vai na porta de dados do Pi, não na de
energia.

No Rhapsody, como root, na pasta que contém `guest`, `net` e `usb`, depois de
instalar o driver:

```sh
sh net/dhcpc/install.sh
sh guest/rede.sh UHCIUSB Default dhcp NOME
```

Reinicie. `NOME` é o nome do computador. Para endereço fixo, veja
[REDE.md](../docs/REDE.md).

- A interface `en0` existe desde a partida, com ou sem o Pi. Ele pode ser ligado
  depois; o endereço chega em até um minuto.
- Para ver o estado: `ifconfig en0` e `dmesg | grep -i rndis`.
- Use uma placa de rede por vez: um cartão 3Com encaixado na partida fica com
  `en0`, e o Pi vira `en1`, sem configuração automática.
- Só RNDIS. Aparelhos que só falam CDC Ethernet (ECM, NCM) não funcionam.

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

Rede USB, em 24, 25 e 26/12/2026, com um
[adaptador emulado](../tools/86box/usb-rndis-gadget.patch) que imita o do Linux:

- 8 MB em cada sentido, idênticos, e 66 tamanhos de pacote;
- aparelho ligado depois da partida, tirado e recolocado;
- driver compilado e instalado por estas instruções num sistema sem ele.

## Testado no CF-27, em 26/12/2026

- Pi Zero W: uma página servida pelo próprio Pi abriu no Links.
- Um pendrive FAT foi detectado, e o Workspace ofereceu "Initialize".

## Falta

No CF-27: teclado, mouse e hub USB, e gravar em pendrive. Botão direito; Ctrl, Alt e teclas F; repetição de teclas;
suspender e retomar. Só um pendrive por vez, e o LED do Caps Lock não acende.
