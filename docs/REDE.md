# Rede na DR2

| Caminho | Driver | Situação no 86Box |
|---|---|---|
| 3Com 3C589/3C589D, PC Card de 16 bits | `EtherLink3` com `EtherLink3PCMCIA.table`, da DR2 | funciona: endereço, site real, cópia conferida |
| Intel 82557 PCI | `Intel82557NetworkDriver`, da DR2 | funciona |
| DEC 21140 PCI | `DECchip21140NetworkDriver`, da DR2 | recusa a placa emulada ("unsupported PCI hardware") |
| Rede USB (RNDIS), como a do Raspberry Pi Zero | [`usb`](../usb) | funciona; no CF-27, uma página do Pi abriu |
| Modem serial, PPP | [`ppp`](../ppp) | funciona |

## No CF-27

O caminho já testado é um **Raspberry Pi Zero pela USB**: veja [`usb`](../usb/README.md).

A alternativa, ainda sem teste no notebook, é uma **3Com 3C589D** (PC Card de 16 bits, não CardBus):

```sh
sh guest/pccard.sh
sh net/dnsrelay/install.sh
sh net/dhcpc/install.sh
sh guest/rede.sh EtherLink3 EtherLink3PCMCIA dhcp NOME
```

Para endereço fixo, troque `dhcp NOME` por `IP ROTEADOR DNS NOME`.

A dúvida é o controlador. O CF-27 tem um Ricoh RL5C478 (CardBus). O driver PCIC
da DR2 procura um 82365 nas portas `3E0h`-`3E1h`, e só o teste no notebook dirá
se a BIOS deixa o Ricoh nesse modo. Se não deixar, será preciso configurá-lo.

## DHCP

A DR2 não traz cliente DHCP; o [`dhcpc`](../net/dhcpc/dhcpc.c) foi escrito aqui.
Testado no 86Box em 22/12/2026: endereço, roteador e DNS na partida, renovação
e partida sem rede. Sem servidor, ele espera 14 s, assume um endereço
`169.254.x.x` e continua tentando. Se o endereço chega depois da partida, o da
partida continua valendo dentro do computador, porque o NetInfo não aceita que
ele mude. No CF-27, recebeu endereço de um Pi Zero;
falta testar num roteador.

Duas armadilhas da DR2: nenhuma porta pode ser reservada antes de alguma
interface ter endereço, e com uma interface em `0.0.0.0` o NetInfo não sobe e a
partida para em "Starting lookupd".

## Emulador

O driver PCMCIABus lê a identificação do cartão a partir de 4 MB. O 3C589D do
86Box só respondia em zero; o ajuste está em
[`tools/86box`](../tools/86box/3c589d-attribute-mirror.patch). Supomos que o
cartão real repita a memória nesse endereço, porque o driver da Apple foi feito
para ele, mas não conferimos isso num cartão.
