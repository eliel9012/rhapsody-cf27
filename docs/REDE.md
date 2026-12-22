# Rede na DR2

| Caminho | Driver | Situação no 86Box |
|---|---|---|
| 3Com 3C589/3C589D, PC Card de 16 bits | `EtherLink3` com `EtherLink3PCMCIA.table`, da DR2 | funciona: endereço, site real, cópia conferida |
| Intel 82557 PCI | `Intel82557NetworkDriver`, da DR2 | funciona |
| DEC 21140 PCI | `DECchip21140NetworkDriver`, da DR2 | recusa a placa emulada ("unsupported PCI hardware") |
| Modem serial, PPP | [`ppp`](../ppp) | funciona |

## No CF-27

O caminho mais simples é uma **3Com 3C589D** (PC Card de 16 bits, não CardBus):

```sh
sh guest/pccard.sh
sh guest/rede.sh EtherLink3 EtherLink3PCMCIA IP ROTEADOR DNS NOME
```

A dúvida é o controlador. O CF-27 tem um Ricoh RL5C478 (CardBus). O driver PCIC
da DR2 procura um 82365 nas portas `3E0h`-`3E1h`, e só o teste no notebook dirá
se a BIOS deixa o Ricoh nesse modo. Se não deixar, será preciso configurá-lo.

A DR2 não tem DHCP, então o endereço é fixo.

## Emulador

O driver PCMCIABus lê a identificação do cartão a partir de 4 MB. O 3C589D do
86Box só respondia em zero; o ajuste está em
[`tools/86box`](../tools/86box/3c589d-attribute-mirror.patch). Supomos que o
cartão real repita a memória nesse endereço, porque o driver da Apple foi feito
para ele, mas não conferimos isso num cartão.
