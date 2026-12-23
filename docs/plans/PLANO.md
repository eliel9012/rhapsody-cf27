# Plano por fases

**Objetivo:** Rhapsody DR2 (Intel) no Panasonic CF-27EJ6K3EE com cor em 800x600, som, rede, USB e programas de Mac 68k, chegando ao notebook com o máximo já testado em emulador.

**Regras**
- O disco atual do CF-27 (Windows XP e 98 SE) não é alterado: usamos outro disco ou CompactFlash.
- Mídia da Apple, ROMs, imagens de disco e drivers de terceiros sem licença nunca entram no Git.
- Antes de cada driver novo, uma cópia do disco virtual. O driver VGA continua instalado como reserva.
- "Pronto" exige teste registrado, dizendo onde foi feito: 86Box ou CF-27.

## Paridade do emulador

Usamos a versão em desenvolvimento do 86Box (7.0, commit 23f3903), compilada com `AUTOMATION=ON`. A 6.0 não tem aparelhos USB nem controle por comandos.

| Parte | CF-27 | 86Box 7.0-dev | Testável antes? |
|---|---|---|---|
| CPU, chipset | PII móvel 300, 440BX/PIIX4 | PII 300, 440BX/PIIX4 (ABIT BF6) | sim, visto funcionando |
| Disco, CD, PS/2 | IDE, PS/2 | iguais | sim, visto funcionando |
| Vídeo | NeoMagic 256AV | não há; S3 e Bochs VBE | só VBE; NeoMagic exige emulação própria ou o aparelho |
| Som | YMF744 | `snd_ymf7xx.c` no código | esperado, falta testar |
| USB | UHCI (PIIX4) | UHCI com teclado, mouse, hub e pendrive | esperado, falta testar |
| PC Card | Ricoh RL5c478 (CardBus) | soquetes compatíveis com 82365, outra ponte | parte: a placa sim, a ponte Ricoh não |

## Fase 1: sistema base (86Box)
- [x] Instalar a DR2 em disco IDE de 2 GB, com som e rede desligados (86Box, 22/12/2026)
- [ ] Passar pelo assistente inicial, chegar à área de trabalho, desligar e guardar cópia do disco limpo
- [ ] Instalar DeveloperTools e DeveloperLibs; compilar e carregar um driver mínimo
- [ ] Canal de arquivos entre o Mac e a máquina virtual
**Pronto quando:** um driver compilado dentro do Rhapsody carrega e escreve no log.

## Fase 2: cor em 800x600
- [x] Cor no 86Box com um driver da própria DR2 (#9 Motion 771, 800x600, RGB:555/16; 22/12/2026)
- [ ] Driver VBE genérico para DriverKit. O VBE do OPENSTEP 4.2 depende do carregador dele e não serve como está; o driver S3 da DR2 contém uma classe VESA que chama a BIOS de vídeo, prova de que é possível
- [ ] Testar em duas placas emuladas
**Pronto quando:** 800x600 em 15/16 bits funciona em ambas, e um modo inválido volta para VGA.

## Fase 3: primeira ida ao CF-27
- [ ] Coletar no XP/98 os dados que faltam (docs/HARDWARE.md)
- [ ] Gravar a imagem num disco separado e iniciar em VGA; guardar o log
- [ ] Testar o VBE no aparelho
**Pronto quando:** a área de trabalho abre no CF-27. Fica cedo de propósito, para descobrir logo os problemas reais.

## Fase 4: NeoMagic nativo
- [ ] Modo 800x600 no painel sem depender da BIOS (referência: driver do X.Org, licença permissiva)
- [ ] Modelo simplificado do NM2200 no 86Box para achar erros de programação
- [ ] Cursor por hardware e aceleração, se o DriverKit permitir
**Pronto quando:** funciona no CF-27 após dez partidas seguidas.

## Fase 5: som
- [ ] Driver PCI próprio para o YMF744, testado no 86Box (referência: `yds` do NetBSD/OpenBSD, BSD). O microcódigo é da Yamaha: verificar os termos antes de distribuir
- [ ] Reserva: modo compatível com Sound Blaster Pro, com o driver SB da DR2
**Pronto quando:** um tom conhecido toca pelo sistema com a frequência certa no 86Box, e o CF-27 toca som.

## Fase 6: USB
- [ ] Avaliar os drivers UHCI que já existem para OPENSTEP 4.2 (SLSX, licença BSD; turbolent, sem licença declarada) e recompilar para a DR2
- [ ] Armazenamento, depois mouse e teclado (reaproveitando nosso leitor HID do driver do NT)
**Pronto quando:** pendrive monta e mouse funciona no 86Box com USB e no CF-27.

## Fase 7: rede
- [x] Intel 82557 no 86Box, com o driver da DR2
- [x] 3Com 3C589D em PC Card no 86Box, com os drivers da DR2
- [x] Discagem pela serial, com PPP
- [x] DHCP
- [ ] CF-27: ativar o modo 82365 na ponte Ricoh e testar uma 3C589D
- [x] Cliente [SSH](../../ssh) e [TLS 1.2](../../tls)
- [ ] Navegador que abra sites de hoje
Detalhes em [REDE.md](../REDE.md).

## Fase 8: programas de Mac 68k
- [ ] Basilisk II (GPL) reduzido ao GCC 2.7.2 da DR2, com tela, teclado, mouse e som
- [ ] Tela cheia, pasta compartilhada e copiar/colar, no espírito da Blue Box
Exige ROM de Mac e Mac OS do usuário. Programas PowerPC ficam fora.

## Fase 9: disco final
- [ ] Imagem com VGA, VBE e NeoMagic escolhíveis na partida e coleta de log
- [ ] Teste completo no CF-27 e guia de gravação

## Riscos
1. A BIOS do CF-27 pode ter senha ou ver o disco com outra geometria. Conferir na fase 3.
2. DR2 não foi testada pela Apple em Pentium II, e há relatos de falha com mais de 192 MB.
3. Drivers do OPENSTEP não são garantidos na DR2: sempre recompilar.
4. Varreduras PCI do OPENSTEP podem ver só a função 0; o USB do PIIX4 é a função 2.
